// AP startup. Copied below 1 MiB and entered through a SIPI in real mode at CS = base >> 4, IP = 0.
// %ebx holds the physical base from the first instructions on; every blob access is relative to it.

.set CR0_PE, 0x00000001
.set CR0_PG, 0x80000000
.set CR4_PAE, 0x00000020
.set MSR_EFER, 0xC0000080

.set GDT_CODE32, 0x08
.set GDT_DATA32, 0x10
.set GDT_CODE64, 0x18

.section .rodata.smp_trampoline, "a"

.global smp_trampoline_start
.global smp_trampoline_end
.global smp_trampoline_efer
.global smp_trampoline_kernel_cr3
.global smp_trampoline_stack_top
.global smp_trampoline_startup_cr3
.global smp_trampoline_logical_id

.code16
smp_trampoline_start:
    cli
    cld

    movw %cs, %ax
    movw %ax, %ds
    movzwl %ax, %ebx
    shll $4, %ebx

    leal gdt - smp_trampoline_start(%ebx), %eax
    movl %eax, gdt_pointer + 2 - smp_trampoline_start
    leal protected_mode - smp_trampoline_start(%ebx), %eax
    movl %eax, far_protected - smp_trampoline_start

    lgdtl gdt_pointer - smp_trampoline_start

    // Written, not or-ed: INIT leaves CD and NW set, which would keep the caches off.
    movl $CR0_PE, %eax
    movl %eax, %cr0

    ljmpl *far_protected - smp_trampoline_start

.code32
protected_mode:
    movw $GDT_DATA32, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss

    movl %cr4, %eax
    orl $CR4_PAE, %eax
    movl %eax, %cr4

    movl smp_trampoline_startup_cr3 - smp_trampoline_start(%ebx), %eax
    movl %eax, %cr3

    movl $MSR_EFER, %ecx
    movl smp_trampoline_efer - smp_trampoline_start(%ebx), %eax
    movl smp_trampoline_efer + 4 - smp_trampoline_start(%ebx), %edx
    wrmsr

    leal long_mode - smp_trampoline_start(%ebx), %eax
    movl %eax, far_long - smp_trampoline_start(%ebx)

    movl $(CR0_PG | CR0_PE), %eax
    movl %eax, %cr0

    ljmpl *far_long - smp_trampoline_start(%ebx)

.code64
long_mode:
    movl %ebx, %ebx

    movq smp_trampoline_kernel_cr3 - smp_trampoline_start(%rbx), %rax
    movq smp_trampoline_stack_top - smp_trampoline_start(%rbx), %rsp
    movl smp_trampoline_logical_id - smp_trampoline_start(%rbx), %edi

    // The kernel CR3 has no low identity map, so it is loaded from the high half.
    movabsq $smp_ap_high_entry, %rcx
    jmpq *%rcx

.balign 8
gdt:
    .quad 0
    .quad 0x00CF9A000000FFFF
    .quad 0x00CF92000000FFFF
    .quad 0x00AF9A000000FFFF
gdt_end:

gdt_pointer:
    .word gdt_end - gdt - 1
    .long 0

far_protected:
    .long 0
    .word GDT_CODE32

far_long:
    .long 0
    .word GDT_CODE64

.balign 8
smp_trampoline_efer:
    .quad 0
smp_trampoline_kernel_cr3:
    .quad 0
smp_trampoline_stack_top:
    .quad 0
smp_trampoline_startup_cr3:
    .long 0
smp_trampoline_logical_id:
    .long 0
smp_trampoline_end:

.section .text, "ax"
.code64

smp_ap_high_entry:
    movq %rax, %cr3
    xorl %ebp, %ebp
    call smp_ap_entry

1:
    cli
    hlt
    jmp 1b
