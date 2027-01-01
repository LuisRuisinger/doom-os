/* arch/x86_64/idt/idt_stubs.S */

.altmacro
.intel_syntax noprefix

.extern x86_64_idt_dispatch

// =================================================================================================
// Common entry
//
// Stack on entry:
//   rsp + 0x00: vector
//   rsp + 0x08: error code
//   rsp + 0x10: rip
//   rsp + 0x18: cs
//   rsp + 0x20: rflags
//   rsp + 0x28: interrupted rsp
//   rsp + 0x30: interrupted ss
//
// The dispatch function receives a pointer to kernel::arch::x86_64::idt::frame in rdi. The CPU
// aligns rsp to 16 bytes before it pushes (Intel SDM 3A, 7.14.2), and the 22 values of the frame
// keep it aligned for the call.
// =================================================================================================

.section .text, "ax"
.code64

.type x86_64_idt_common, @function
x86_64_idt_common:
    cli
    cld

    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15

    mov rdi, rsp
    call x86_64_idt_dispatch

    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax

    add rsp, 16
    iretq

.size x86_64_idt_common, . - x86_64_idt_common

// =================================================================================================
// One stub per vector, and the table of their addresses
//
// Some exceptions come with an error code. The others push a 0 instead, so that every frame looks
// the same.
// =================================================================================================

.macro IDT_STUB vector
    .type x86_64_idt_stub_\vector, @function
x86_64_idt_stub_\vector:
    .if (\vector != 8) && (\vector != 10) && (\vector != 11) && (\vector != 12) && \
        (\vector != 13) && (\vector != 14) && (\vector != 17) && (\vector != 21) && \
        (\vector != 29) && (\vector != 30)
        push 0
    .endif
    push \vector
    jmp x86_64_idt_common

    .pushsection .rodata
    .quad x86_64_idt_stub_\vector
    .popsection
.endm

.section .rodata, "a"
.balign 8

.global x86_64_idt_stub_table
.type x86_64_idt_stub_table, @object
x86_64_idt_stub_table:

.text

.set i, 0
.rept 256
    IDT_STUB %i
    .set i, i + 1
.endr

.section .rodata
.size x86_64_idt_stub_table, . - x86_64_idt_stub_table

.section .note.GNU-stack, "", @progbits
