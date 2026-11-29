#ifndef DOOM_OS_ARCH_X86_64_CPU_BOOT_STACK_HPP_
#define DOOM_OS_ARCH_X86_64_CPU_BOOT_STACK_HPP_

extern "C" char boot_stack_guard[];
extern "C" char boot_stack_top[];

extern "C" char boot_ist_double_fault_guard[];
extern "C" char boot_ist_double_fault_top[];

extern "C" char boot_ist_nmi_guard[];
extern "C" char boot_ist_nmi_top[];

extern "C" char boot_ist_machine_check_guard[];
extern "C" char boot_ist_machine_check_top[];

#endif  // DOOM_OS_ARCH_X86_64_CPU_BOOT_STACK_HPP_
