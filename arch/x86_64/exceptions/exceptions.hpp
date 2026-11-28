#ifndef DOOM_OS_ARCH_X86_64_EXCEPTIONS_EXCEPTIONS_HPP_
#define DOOM_OS_ARCH_X86_64_EXCEPTIONS_EXCEPTIONS_HPP_

#include "arch/x86_64/cpu/cpu.hpp"
#include "arch/x86_64/idt/idt.hpp"
#include "arch/x86_64/trap/frame.hpp"
#include "kernel/core/types.hpp"
#include "kernel/init/component.hpp"

namespace kernel::arch::x86_64::exceptions {

using kernel::core::u64;
using kernel::core::u8;
using kernel::core::usize;

static constexpr u8 CPU_EXCEPTION_COUNT = 32;

using exception_frame = kernel::arch::x86_64::trap::frame;

const char *exception_name(u8 vector);

using exception_handler = void (*)(cpu::core this_core, exception_frame &frame);

[[noreturn]] void panic_unhandled_exception(const exception_frame &frame);

#define DOOM_OS_CONCAT_INNER(lhs, rhs) lhs##rhs
#define DOOM_OS_CONCAT(lhs, rhs)       DOOM_OS_CONCAT_INNER(lhs, rhs)

#define DOOM_OS_EXCEPTION_HANDLER_SYMBOL(vector) \
    DOOM_OS_CONCAT(doom_os_exception_handler_vector_, vector)

#define DEFINE_EXCEPTION_HANDLER(vector)                              \
    extern "C" void DOOM_OS_EXCEPTION_HANDLER_SYMBOL(vector)(         \
        ::kernel::arch::x86_64::cpu::core this_core,                  \
        ::kernel::arch::x86_64::exceptions::exception_frame & frame); \
                                                                      \
    extern "C" void DOOM_OS_EXCEPTION_HANDLER_SYMBOL(vector)(         \
        ::kernel::arch::x86_64::cpu::core this_core [[maybe_unused]], \
        ::kernel::arch::x86_64::exceptions::exception_frame & frame [[maybe_unused]])

struct component : kernel::init::component<component, idt::gate_table> {
    using scope = kernel::init::global;
    static constexpr auto *name = "EXCEPTIONS";

    static kernel::init::init_result describe_gates(idt::gate_table &gates);

    template <typename View>
    static kernel::init::init_result init(View view)
    {
        return describe_gates(own(view));
    }
};

}  // namespace kernel::arch::x86_64::exceptions

#endif  // DOOM_OS_ARCH_X86_64_EXCEPTIONS_EXCEPTIONS_HPP_
