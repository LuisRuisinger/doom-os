
#include "arch/x86_64/tss/tss.hpp"

#include "kernel/core/cast.hpp"
#include "kernel/core/utils/array.hpp"

namespace kernel::arch::x86_64::tss {

namespace {

using kernel::core::utils::array;

struct ist_storage {
    alignas(16) array<u8, IST_STACK_SIZE> double_fault;
    alignas(16) array<u8, IST_STACK_SIZE> nmi;
    alignas(16) array<u8, IST_STACK_SIZE> machine_check;
};

ist_storage m_bsp_stacks{};

[[nodiscard]] u64 top_of(array<u8, IST_STACK_SIZE> &stack)
{
    return stack.end() as(u64);
}

}  // namespace

void state::clear()
{
    layout_m.reserved0 = 0;

    // NOLINTNEXTLINE(modernize-loop-convert): a reference into a packed field cannot bind
    for (u8 i = 0; i < PRIVILEGE_STACK_COUNT; ++i) {
        layout_m.rsp[i] = 0;
    }

    layout_m.reserved1 = 0;

    // NOLINTNEXTLINE(modernize-loop-convert)
    for (u8 i = 0; i < INTERRUPT_STACK_COUNT; ++i) {
        layout_m.ist[i] = 0;
    }

    layout_m.reserved2 = 0;
    layout_m.reserved3 = 0;
    layout_m.io_map_base = IO_MAP_DISABLED_BASE;
}

bool state::set_privilege_stack(u8 privilege_level, u64 stack_top)
{
    if (privilege_level >= PRIVILEGE_STACK_COUNT) {
        return false;
    }

    layout_m.rsp[privilege_level] = stack_top;
    return true;
}

bool state::set_interrupt_stack(interrupt_stack stack, u64 stack_top)
{
    const u8 stack_index = stack as(u8);

    if (stack_index == NO_INTERRUPT_STACK || stack_index > INTERRUPT_STACK_COUNT) {
        return false;
    }

    layout_m.ist[stack_index - 1] = stack_top;
    return true;
}

u64 state::interrupt_stack_top(interrupt_stack stack) const
{
    const u8 stack_index = stack as(u8);

    if (stack_index == NO_INTERRUPT_STACK || stack_index > INTERRUPT_STACK_COUNT) {
        return 0;
    }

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

kernel::init::init_result core_component::init_tss(state &self, cpu::core this_core)
{
    // AP IST stacks come from SMP bring-up, which doesn't exist yet.
    if (this_core.logical_id != cpu::BSP_LOGICAL_ID) {
        return kernel::core::Err(kernel::init::init_error::DEPENDENCY_UNAVAILABLE);
    }

    self.clear();
    self.set_interrupt_stack(interrupt_stack::DOUBLE_FAULT, top_of(m_bsp_stacks.double_fault));
    self.set_interrupt_stack(interrupt_stack::NMI, top_of(m_bsp_stacks.nmi));
    self.set_interrupt_stack(interrupt_stack::MACHINE_CHECK, top_of(m_bsp_stacks.machine_check));

    return kernel::core::Ok();
}

const state &core_component::of(cpu::core this_core)
{
    return cpu::per_core_slots<core_component>::values_m[this_core.logical_id];
}

}  // namespace kernel::arch::x86_64::tss
