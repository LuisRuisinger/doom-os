#include "arch/x86_64/smp/bringup.hpp"

#include "arch/x86_64/tss/tss.hpp"
#include "config/layout.h"
#include "kernel/core/cast.hpp"
#include "kernel/core/utils/array.hpp"
#include "kernel/debug/kprint.hpp"
#include "kernel/kernel.hpp"
#include "kernel/sync/atomic.hpp"
#include "kernel/sync/ranked_lock.hpp"

namespace kernel::arch::x86_64::smp {

namespace {

using kernel::core::Err;
using kernel::core::Ok;
using kernel::core::Result;
using kernel::core::uptr;
using kernel::core::usize;
using kernel::core::utils::array;
using kernel::mm::mm_error;
using kernel::mm::page_prot;
using kernel::sync::atomic;
using kernel::sync::irq_guard;
using kernel::sync::memory_order;

namespace vmm = kernel::mm::vmm;

enum class core_state : u8 {
    OFFLINE,
    ONLINE,
    FAILED
};

constexpr u64 INIT_TO_SIPI_US = 10'000;
constexpr u64 SIPI_GAP_US = 200;
constexpr u64 ONLINE_TIMEOUT_US = 1'000'000;
constexpr u64 POLL_US = 100;

constexpr usize                   STACK_COUNT = 4;
constexpr array<u64, STACK_COUNT> STACK_SIZES{
    DOOM_OS_KERNEL_STACK_SIZE,  // base stack
    DOOM_OS_IST_STACK_SIZE,     // #DF
    DOOM_OS_IST_STACK_SIZE,     // NMI
    DOOM_OS_IST_STACK_SIZE,     // #MC
};

array<atomic<u8>, cpu::MAX_CORE_COUNT> m_states;

// Allocate all stacks an execution core needs: base stack, #DF, NMI, #MC
[[nodiscard]] Result<u64, mm_error> alloc_stacks(cpu::core core)
{
    array<u64, STACK_COUNT> tops;
    for (usize i = 0; i < STACK_COUNT; ++i) {
        auto stack = vmm::alloc(irq_guard{}, STACK_SIZES[i], page_prot::KERNEL_DATA);

        // relase all previous allocated stacks (all or nothing)
        if (stack.is_err()) {
            for (usize j = 0; j < i; ++j)
                (void)
                    vmm::free(irq_guard{}, (tops[j] - STACK_SIZES[j]) as(void *), STACK_SIZES[j]);

            vmm::reclaim();
            return Err(stack.unwrap_err_ref());
        }

        tops[i] = (stack.unwrap_ref() as(uptr)) + STACK_SIZES[i];
    }

    tss::provide_ist(
        core,
        tss::ist_tops(
            tops[1],  // #DF
            tops[2],  // NMI
            tops[3])  // #MC
    );
    return Ok(tops[0]);
}

[[nodiscard]] bool start(
    cpu::core core, u32 apic_id, const trampoline &entry, const tsc::clock &clock)
{
    // allocate core stacks
    const auto stack_top = alloc_stacks(core);

    if (stack_top.is_err()) {
        m_states[core.logical_id].store(core_state::FAILED as(u8), memory_order::RELEASE);
        return false;
    }

    entry.prepare(core.logical_id, stack_top.unwrap_ref());

    // wakeup sequence
    lapic::send_init_ipi(apic_id);
    clock.delay_us(INIT_TO_SIPI_US);
    lapic::send_startup_ipi(apic_id, entry.vector());
    clock.delay_us(SIPI_GAP_US);
    lapic::send_startup_ipi(apic_id, entry.vector());

    // poll core state
    for (u64 waited = 0; waited < ONLINE_TIMEOUT_US; waited += POLL_US) {
        const auto state = m_states[core.logical_id].load(memory_order::ACQUIRE) as(core_state);

        if (state != core_state::OFFLINE)
            return state == core_state::ONLINE;

        clock.delay_us(POLL_US);
    }

    // fail state capture, unless the core got online just now
    u8 state = core_state::OFFLINE as(u8);

    if (!m_states[core.logical_id].compare_exchange(state, core_state::FAILED as(u8)))
        return state == core_state::ONLINE as(u8);

    lapic::send_init_ipi(apic_id);

    return false;
}

}  // namespace

kernel::init::init_result bringup_component::start_all(
    const registry &cores, const trampoline &entry, const tsc::clock &clock)
{
    m_states[cpu::BSP_LOGICAL_ID].store(core_state::ONLINE as(u8), memory_order::RELEASE);
    lapic::go_online();
    mmu::tlb::flush();

    u32 online = 1;  // BSP
    for (u32 id = 1; id < cores.count(); ++id)
        if (start(cpu::core{id}, cores.apic_id(id), entry, clock))
            ++online;

    KPRINTLN(
        "[smp] {} of {} cores online, {} skipped by the registry",
        online,
        cores.count(),
        cores.skipped());

    return Ok();
}

}  // namespace kernel::arch::x86_64::smp

extern "C" void smp_ap_entry(kernel::core::u32 id)
{
    namespace x86 = kernel::arch::x86_64;

    const auto core = x86::cpu::enter_core(id);
    const auto state =
        kernel::kernel_ap_main(core) ? x86::smp::core_state::ONLINE : x86::smp::core_state::FAILED;

    auto seen = x86::smp::core_state::OFFLINE as(kernel::core::u8);

    // A core that failed or was given up on must not go online, every shootdown would wait for it.
    if (!x86::smp::m_states[id].compare_exchange(seen, state as(kernel::core::u8)) ||
        state == x86::smp::core_state::FAILED)
        x86::cpu::halt();

    x86::lapic::go_online();
    x86::mmu::tlb::flush();
    x86::cpu::idle();  // TODO scheduler registry
}
