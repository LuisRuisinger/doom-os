#include "arch/x86_64/mmu/tlb.hpp"

#include <bit>

#include "arch/x86_64/cpu/cpu.hpp"
#include "arch/x86_64/cpu/registers.hpp"
#include "kernel/core/types.hpp"
#include "kernel/core/utils/array.hpp"
#include "kernel/irq/irq.hpp"
#include "kernel/sync/atomic.hpp"
#include "kernel/sync/ranked_lock.hpp"

namespace kernel::arch::x86_64::mmu::tlb {

namespace {

using kernel::core::u64;
using kernel::core::u8;
using kernel::core::utils::array;
using kernel::sync::atomic;
using kernel::sync::memory_order;

// Generation a core read before its last flush. On its own cache line, others wait for it.
struct alignas(cpu::CACHE_LINE_SIZE) core_state {
    atomic<u64> flushed{0};
};

constinit array<core_state, cpu::MAX_CORE_COUNT> m_cores{};
constinit atomic<u64>                            m_generation{0};

kernel::irq::desc *m_request = nullptr;  // what other cores send to make this one flush

void on_request(void * /*unused*/)
{
    flush();
}

}  // namespace

kernel::init::init_result component::init_request()
{
    constexpr u8 HIGHEST_PRIORITY = 15;

    const auto request =
        kernel::irq::request(HIGHEST_PRIORITY, on_request, nullptr, "tlb-shootdown");

    if (request.is_err())
        return kernel::core::Err(kernel::init::init_error::CAPACITY_EXCEEDED);

    m_request = request.unwrap_ref();

    return kernel::core::Ok();
}

void flush()
{
    const u64 seen = m_generation.load();
    const u64 cr4 = cpu::read_cr4();

    // Writing CR3 keeps global pages, toggling PGE drops everything.
    if ((cr4 & cpu::CR4_PAGE_GLOBAL_ENABLE) != 0) {
        cpu::write_cr4(cr4 & ~cpu::CR4_PAGE_GLOBAL_ENABLE);
        cpu::write_cr4(cr4);
    } else {
        cpu::write_cr3(cpu::read_cr3());
    }

    m_cores[cpu::current_core()].flushed.store(seen, memory_order::RELEASE);
}

void shootdown()
{
    u64 wanted = 0;
    u64 others = 0;

    {
        const kernel::sync::irq_guard irq;

        wanted = m_generation.fetch_add(1) + 1;
        flush();
        others = lapic::interrupt_others(kernel::irq::vector_of(*m_request));
    }

    for (u64 rest = others; rest != 0; rest &= rest - 1)
        while (m_cores[std::countr_zero(rest)].flushed.load(memory_order::ACQUIRE) < wanted)
            cpu::relax();
}

}  // namespace kernel::arch::x86_64::mmu::tlb
