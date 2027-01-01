#ifndef DOOM_OS_ARCH_X86_64_EXCEPTIONS_EXCEPTIONS_HPP_
#define DOOM_OS_ARCH_X86_64_EXCEPTIONS_EXCEPTIONS_HPP_

#include "arch/x86_64/cpu/cpu.hpp"
#include "arch/x86_64/idt/idt.hpp"
#include "kernel/core/types.hpp"
#include "kernel/init/component.hpp"

namespace kernel::arch::x86_64::exceptions {

using kernel::core::u64;
using kernel::core::u8;
using kernel::core::usize;

static constexpr u8 CPU_EXCEPTION_COUNT = 32;

using exception_frame = kernel::arch::x86_64::idt::frame;

const char *exception_name(u8 vector);

[[noreturn]] void panic_unhandled_exception(const exception_frame &frame);

#define DOOM_OS_CPU_EXCEPTIONS(X)                           \
    X(DIVIDE_ERROR, 0, fault_exception_type)                \
    X(DEBUG_EXCEPTION, 1, debug_exception_type)             \
    X(NON_MASKABLE_INTERRUPT, 2, nmi_exception_type)        \
    X(BREAKPOINT, 3, trap_exception_type)                   \
    X(OVERFLOW, 4, trap_exception_type)                     \
    X(BOUND_RANGE_EXCEEDED, 5, fault_exception_type)        \
    X(INVALID_OPCODE, 6, fault_exception_type)              \
    X(DEVICE_NOT_AVAILABLE, 7, fault_exception_type)        \
    X(DOUBLE_FAULT, 8, double_fault_exception_type)         \
    X(COPROCESSOR_SEGMENT_OVERRUN, 9, fault_exception_type) \
    X(INVALID_TSS, 10, fault_exception_type)                \
    X(SEGMENT_NOT_PRESENT, 11, fault_exception_type)        \
    X(STACK_SEGMENT_FAULT, 12, fault_exception_type)        \
    X(GENERAL_PROTECTION, 13, fault_exception_type)         \
    X(PAGE_FAULT, 14, fault_exception_type)                 \
    X(RESERVED_15, 15, reserved_exception_type)             \
    X(X87_FLOATING_POINT, 16, fault_exception_type)         \
    X(ALIGNMENT_CHECK, 17, fault_exception_type)            \
    X(MACHINE_CHECK, 18, machine_check_exception_type)      \
    X(SIMD_FLOATING_POINT, 19, fault_exception_type)        \
    X(VIRTUALIZATION, 20, fault_exception_type)             \
    X(CONTROL_PROTECTION, 21, fault_exception_type)         \
    X(RESERVED_22, 22, reserved_exception_type)             \
    X(RESERVED_23, 23, reserved_exception_type)             \
    X(RESERVED_24, 24, reserved_exception_type)             \
    X(RESERVED_25, 25, reserved_exception_type)             \
    X(RESERVED_26, 26, reserved_exception_type)             \
    X(RESERVED_27, 27, reserved_exception_type)             \
    X(HYPERVISOR_INJECTION, 28, fault_exception_type)       \
    X(VMM_COMMUNICATION, 29, fault_exception_type)          \
    X(SECURITY, 30, fault_exception_type)                   \
    X(RESERVED_31, 31, reserved_exception_type)

#define DOOM_OS_EXCEPTION_VECTOR(name, vector, type) inline constexpr u8 name = vector;

DOOM_OS_CPU_EXCEPTIONS(DOOM_OS_EXCEPTION_VECTOR)

#undef DOOM_OS_EXCEPTION_VECTOR

#define DOOM_OS_EXCEPTION_HANDLER_SYMBOL(name) doom_os_exception_handler_##name

/**
 * @brief Defines the handler of an exception, in place of the default that panics. Anywhere in the
 * kernel, so that the module that deals with an exception owns its handler:
 *
 *   DEFINE_EXCEPTION_HANDLER(PAGE_FAULT) { ... this_core, frame ... }
 */
#define DEFINE_EXCEPTION_HANDLER(name)                                                \
    static_assert(                                                                    \
        ::kernel::arch::x86_64::exceptions::name <                                    \
        ::kernel::arch::x86_64::exceptions::CPU_EXCEPTION_COUNT);                     \
                                                                                      \
    extern "C" void DOOM_OS_EXCEPTION_HANDLER_SYMBOL(name)(                           \
        ::kernel::arch::x86_64::cpu::core this_core,                                  \
        ::kernel::arch::x86_64::exceptions::exception_frame & frame,                  \
        void *);                                                                      \
                                                                                      \
    extern "C" void DOOM_OS_EXCEPTION_HANDLER_SYMBOL(name)(                           \
        ::kernel::arch::x86_64::cpu::core this_core [[maybe_unused]],                 \
        ::kernel::arch::x86_64::exceptions::exception_frame & frame [[maybe_unused]], \
        void *)

struct component : kernel::init::component<
                       component, kernel::init::no_resource, kernel::arch::x86_64::idt::component> {
    static constexpr auto *name = "EXCEPTIONS";

    static kernel::init::init_result bind_vectors();

    template <typename View>
    static kernel::init::init_result init(View /*unused*/)
    {
        return bind_vectors();
    }
};

}  // namespace kernel::arch::x86_64::exceptions

#endif  // DOOM_OS_ARCH_X86_64_EXCEPTIONS_EXCEPTIONS_HPP_
