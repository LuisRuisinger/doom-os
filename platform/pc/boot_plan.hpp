#ifndef DOOM_OS_PLATFORM_PC_BOOT_PLAN_HPP_
#define DOOM_OS_PLATFORM_PC_BOOT_PLAN_HPP_

#include "arch/x86_64/cpu/cpu.hpp"
#include "arch/x86_64/cpu/fpu.hpp"
#include "arch/x86_64/exceptions/exceptions.hpp"
#include "arch/x86_64/idt/idt.hpp"
#include "arch/x86_64/lapic/lapic.hpp"
#include "arch/x86_64/mmu/mmu.hpp"
#include "arch/x86_64/smp/registry.hpp"
#include "arch/x86_64/tsc/tsc.hpp"
#include "kernel/init/component.hpp"
#include "kernel/runtime/init.hpp"
#include "platform/pc/early_console.hpp"

namespace kernel::platform {

using early_boot_roots = kernel::init::type_list<pc::early_console::component>;

using boot_roots = kernel::init::type_list<
    kernel::arch::x86_64::idt::core_component, kernel::arch::x86_64::cpu::fpu_component,
    kernel::arch::x86_64::mmu::core_component, kernel::arch::x86_64::lapic::core_component,
    kernel::arch::x86_64::tsc::component, kernel::arch::x86_64::smp::component,
    kernel::runtime::component>;

inline kernel::arch::x86_64::cpu::core enter_bsp()
{
    return kernel::arch::x86_64::cpu::enter_core(kernel::arch::x86_64::cpu::BSP_LOGICAL_ID);
}

}  // namespace kernel::platform

#endif  // DOOM_OS_PLATFORM_PC_BOOT_PLAN_HPP_
