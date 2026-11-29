#ifndef DOOM_OS_PLATFORM_PC_BOOT_PLAN_HPP_
#define DOOM_OS_PLATFORM_PC_BOOT_PLAN_HPP_

#include "arch/x86_64/cpu/boot_stack.hpp"
#include "arch/x86_64/cpu/cpu.hpp"
#include "arch/x86_64/cpu/fpu.hpp"
#include "arch/x86_64/exceptions/exceptions.hpp"
#include "arch/x86_64/idt/idt.hpp"
#include "arch/x86_64/lapic/lapic.hpp"
#include "arch/x86_64/mmu/mmu.hpp"
#include "arch/x86_64/smp/registry.hpp"
#include "arch/x86_64/smp/trampoline.hpp"
#include "arch/x86_64/tsc/tsc.hpp"
#include "arch/x86_64/tss/tss.hpp"
#include "kernel/core/cast.hpp"
#include "kernel/init/component.hpp"
#include "kernel/runtime/init.hpp"
#include "platform/pc/early_console.hpp"

namespace kernel::platform {

using early_boot_roots = kernel::init::type_list<pc::early_console::component>;

using boot_roots = kernel::init::type_list<
    kernel::arch::x86_64::idt::core_component, kernel::arch::x86_64::cpu::fpu_component,
    kernel::arch::x86_64::mmu::core_component, kernel::arch::x86_64::lapic::core_component,
    kernel::arch::x86_64::tsc::component, kernel::arch::x86_64::smp::registry_component,
    kernel::arch::x86_64::smp::trampoline_component, kernel::runtime::component>;

inline kernel::arch::x86_64::cpu::core enter_bsp()
{
    namespace x86 = kernel::arch::x86_64;

    const auto bsp = x86::cpu::enter_core(x86::cpu::BSP_LOGICAL_ID);
    const auto top = [](const char *symbol) { return symbol as(kernel::core::uptr); };

    x86::tss::provide_ist(
        bsp,
        {
            .double_fault = top(boot_ist_double_fault_top),
            .nmi = top(boot_ist_nmi_top),
            .machine_check = top(boot_ist_machine_check_top),
        });

    return bsp;
}

}  // namespace kernel::platform

#endif  // DOOM_OS_PLATFORM_PC_BOOT_PLAN_HPP_
