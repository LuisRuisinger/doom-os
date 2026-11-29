
#include "arch/x86_64/tss/tss.hpp"

#include "kernel/core/cast.hpp"
#include "kernel/core/utils/array.hpp"

namespace kernel::arch::x86_64::tss {

namespace {

kernel::core::utils::array<ist_tops, cpu::MAX_CORE_COUNT> m_provided{};

}  // namespace

void provide_ist(cpu::core core, ist_tops tops)
{
    m_provided[core.logical_id] = tops;
}

void state::clear()
{
    layout_m.reserved0 = 0;

    // NOLINTNEXTLINE(modernize-loop-convert): a reference into a packed field cannot bind
    for (u8 i = 0; i < PRIVILEGE_STACK_COUNT; ++i)
        layout_m.rsp[i] = 0;

    layout_m.reserved1 = 0;

    // NOLINTNEXTLINE(modernize-loop-convert)
    for (u8 i = 0; i < INTERRUPT_STACK_COUNT; ++i)
        layout_m.ist[i] = 0;

    layout_m.reserved2 = 0;
    layout_m.reserved3 = 0;
    layout_m.io_map_base = IO_MAP_DISABLED_BASE;
}

bool state::set_privilege_stack(u8 privilege_level, u64 stack_top)
{
    if (privilege_level >= PRIVILEGE_STACK_COUNT)
        return false;

    layout_m.rsp[privilege_level] = stack_top;
    return true;
}

bool state::set_interrupt_stack(interrupt_stack stack, u64 stack_top)
{
    const u8 stack_index = stack as(u8);

    if (stack_index == NO_INTERRUPT_STACK || stack_index > INTERRUPT_STACK_COUNT)
        return false;

    layout_m.ist[stack_index - 1] = stack_top;
    return true;
}

u64 state::interrupt_stack_top(interrupt_stack stack) const
{
    const u8 stack_index = stack as(u8);

    if (stack_index == NO_INTERRUPT_STACK || stack_index > INTERRUPT_STACK_COUNT)
        return 0;

    return layout_m.ist[stack_index - 1];
}

const segment &state::layout() const
{
    return layout_m;
}

u64 state::base() const
{
    return (&layout_m) as(u64);
}

kernel::init::init_result core_component::init_tss(state &self, cpu::core core)
{
    const ist_tops &tops = m_provided[core.logical_id];

    if (tops.double_fault == 0 || tops.nmi == 0 || tops.machine_check == 0)
        return kernel::core::Err(kernel::init::init_error::DEPENDENCY_UNAVAILABLE);

    self.clear();
    self.set_interrupt_stack(interrupt_stack::DOUBLE_FAULT, tops.double_fault);
    self.set_interrupt_stack(interrupt_stack::NMI, tops.nmi);
    self.set_interrupt_stack(interrupt_stack::MACHINE_CHECK, tops.machine_check);

    return kernel::core::Ok();
}

const state &core_component::of(cpu::core this_core)
{
    return cpu::per_core_slots<core_component>::values_m[this_core.logical_id];
}

}  // namespace kernel::arch::x86_64::tss
