
#include "arch/x86_64/lapic/lapic.hpp"

#include <bit>

#include "arch/x86_64/cpu/cpu.hpp"
#include "arch/x86_64/cpu/registers.hpp"
#include "arch/x86_64/mmu/mmu.hpp"
#include "kernel/core/cast.hpp"
#include "kernel/core/result.hpp"
#include "kernel/core/utils/array.hpp"
#include "kernel/debug/kpanic.hpp"
#include "kernel/irq/irq.hpp"
#include "kernel/sync/atomic.hpp"

namespace kernel::arch::x86_64::lapic {

namespace {

using kernel::core::utils::array;
using kernel::sync::atomic;

static_assert(cpu::MAX_CORE_COUNT <= 64, "m_online has one bit per core");

constexpr u8 SPURIOUS_VECTOR = 0xFF;

vaddr_t m_base{};

constinit array<u32, cpu::MAX_CORE_COUNT> m_ids{};  // by logical id, set once the core is online
constinit atomic<u64>                     m_online{0};

kernel::irq::desc *m_error = nullptr;
kernel::irq::desc *m_spurious = nullptr;

void on_error(void * /*unused*/)
{
    KPANIC("lapic: error status {:#010X} on core {}", error_status(), cpu::current_core());
}

void on_spurious(void * /*unused*/)
{
}

inline void barrier()
{
    asm volatile("" ::: "memory");
}

}  // namespace

kernel::init::init_result component::init_lapic()
{
    const u64 base = cpu::read_msr(cpu::MSR_APIC_BASE);

    // In x2APIC mode the registers are not in memory.
    if ((base & (cpu::APIC_BASE_ENABLE | cpu::APIC_BASE_X2APIC)) != cpu::APIC_BASE_ENABLE)
        return kernel::core::Err(kernel::init::init_error::HARDWARE_UNSUPPORTED);

    m_base = mmu::MMIO_MAP_BASE + (base & cpu::APIC_BASE_ADDRESS);

    constexpr auto to_init_error = [](kernel::irq::error) {
        return kernel::init::init_error::CAPACITY_EXCEEDED;
    };

    kernel::irq::set_eoi(eoi);

    // First, so that the vector is still free. Not a real interrupt, so it gets no EOI.
    m_spurious = KTRY(
        kernel::irq::reserve(
            SPURIOUS_VECTOR,
            on_spurious,
            nullptr,
            "lapic-spurious",
            kernel::irq::eoi::NONE)
            .map_err(to_init_error));

    m_error =
        KTRY(kernel::irq::request(15, on_error, nullptr, "lapic-error").map_err(to_init_error));

    return kernel::core::Ok();
}

kernel::init::init_result init_core()
{
    if (m_base == 0)
        return kernel::core::Err(kernel::init::init_error::DEPENDENCY_UNAVAILABLE);

    // Clear Task Priority Register: accept all interrupt classes
    write(reg::tpr, 0);

    // Flat model for destination format
    write(reg::dfr, 0xFFFFFFFF);
    write(reg::ldr, (read(reg::ldr) & 0x00FFFFFF) | 1);

    // Mask legacy LINT0 and LINT1 lines
    write(reg::lvt_lint0, LVT_MASKED);
    write(reg::lvt_lint1, LVT_MASKED);

    // Mask performance counter and thermal monitoring registers
    write(reg::lvt_perf, LVT_MASKED);
    write(reg::lvt_thermal, LVT_MASKED);

    // Configure error interrupt vector and reset ESR
    write(reg::lvt_error, kernel::irq::vector_of(*m_error));
    write(reg::esr, 0);
    write(reg::esr, 0);

    // Enable the APIC hardware and assign the spurious interrupt vector
    write(reg::svr, SVR_APIC_ENABLE | kernel::irq::vector_of(*m_spurious));

    // Clear any dangling in-service interrupts
    eoi();

    return kernel::core::Ok();
}

u32 read(reg r)
{
    barrier();
    const auto *address = (m_base + r as(u32)) as(const volatile u32 *);
    const u32   value = *address;
    barrier();
    return value;
}

void write(reg r, u32 value)
{
    barrier();
    auto *address = (m_base + r as(u32)) as(volatile u32 *);
    *address = value;
    barrier();
}

void eoi()
{
    write(reg::eoi, 0);
}

u32 id()
{
    return read(reg::id) >> 24;
}

u32 version()
{
    return read(reg::version) & 0xFF;
}

u32 error_status()
{
    write(reg::esr, 0);

    return read(reg::esr);
}

void send_ipi(u32 dest_apic_id, u32 vector, u32 flags)
{
    write(reg::icr_high, dest_apic_id << 24);
    write(reg::icr_low, (vector & 0xFF) | flags);

    while ((read(reg::icr_low) & ICR_STATUS_PENDING) != 0) {
        asm volatile("pause" ::: "memory");
    }
}

void send_init_ipi(u32 dest_apic_id)
{
    send_ipi(dest_apic_id, 0, ICR_DELIVERY_INIT | ICR_LEVEL_ASSERT);
}

void send_startup_ipi(u32 dest_apic_id, u8 vector)
{
    send_ipi(dest_apic_id, vector, ICR_DELIVERY_STARTUP | ICR_LEVEL_ASSERT);
}

void go_online()
{
    const u32 core = cpu::current_core();

    m_ids[core] = id();
    m_online.fetch_or(u64{1} << core);
}

u64 interrupt_others(u8 vector)
{
    const u64 others = m_online.load() & ~(u64{1} << cpu::current_core());

    for (u64 rest = others; rest != 0; rest &= rest - 1)
        send_ipi(m_ids[std::countr_zero(rest)], vector, ICR_LEVEL_ASSERT);

    return others;
}

void configure_timer(u8 vector, u32 initial_count, bool periodic, u8 divide_value)
{
    write(reg::timer_div, divide_value & 0x0F);

    u32 lvt = vector;
    if (periodic)
        lvt |= LVT_TIMER_PERIODIC;

    write(reg::lvt_timer, lvt);
    write(reg::timer_init, initial_count);
}

void stop_timer()
{
    write(reg::lvt_timer, LVT_MASKED);
    write(reg::timer_init, 0);
}

}  // namespace kernel::arch::x86_64::lapic
