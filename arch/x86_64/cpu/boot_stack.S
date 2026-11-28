// The BSP's kernel stack for its whole lifetime. The MMU unmaps the guard page below it.

.set BOOT_STACK_SIZE, 16384

.section .bss.boot_stack, "aw", @nobits

.global boot_stack_guard
.global boot_stack_top

.align 4096
boot_stack_guard:
    .skip 4096

boot_stack_bottom:
    .skip BOOT_STACK_SIZE
boot_stack_top:
