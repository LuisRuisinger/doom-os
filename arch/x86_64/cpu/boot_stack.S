// The BSP's stacks for its whole lifetime. The MMU unmaps the guard page below each one.

#include "config/layout.h"

.set BOOT_STACK_SIZE, 16384

.section .bss.boot_stack, "aw", @nobits

.macro guarded_stack name, size
    .global \name\()_guard
    .global \name\()_top

    .align 4096
\name\()_guard:
    .skip 4096
    .skip \size
\name\()_top:
.endm

guarded_stack boot_stack, BOOT_STACK_SIZE
guarded_stack boot_ist_double_fault, DOOM_OS_IST_STACK_SIZE
guarded_stack boot_ist_nmi, DOOM_OS_IST_STACK_SIZE
guarded_stack boot_ist_machine_check, DOOM_OS_IST_STACK_SIZE
