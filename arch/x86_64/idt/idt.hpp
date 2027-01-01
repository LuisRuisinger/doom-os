#ifndef DOOM_OS_ARCH_X86_64_IDT_IDT_HPP_
#define DOOM_OS_ARCH_X86_64_IDT_IDT_HPP_

#include "arch/x86_64/cpu/cpu.hpp"
#include "arch/x86_64/gdt/gdt.hpp"
#include "arch/x86_64/idt/frame.hpp"
#include "arch/x86_64/tss/tss.hpp"
#include "kernel/core/types.hpp"
#include "kernel/init/component.hpp"

/**
 * @brief The way from an interrupt or exception to its C++ handler, the same for all 256 vectors.
 *
 * The interrupt descriptor table points every vector at its stub in idt_stubs.S. That saves the
 * registers and calls the handler bound to the vector. Who owns which vector is up to the users:
 * exceptions own the first 32, kernel::irq the rest.
 */
namespace kernel::arch::x86_64::idt {

using kernel::core::u16;
using kernel::core::u8;

inline constexpr u16 VECTOR_COUNT = 256;

using handler = void (*)(cpu::core, frame &, void *context);

enum class gate_type : u8 {
    INTERRUPT = 0x8E,  // turns interrupts off
    TRAP = 0x8F,       // leaves them on, the stub turns them off
    USER_TRAP = 0xEF,  // may be raised from user mode
};

/**
 * @brief Sets the handler of a vector, which runs with interrupts off. A vector without one panics.
 *
 * @param context Passed to every call of the handler.
 * @pre The vector can't arrive during the call.
 */
void bind(u8 vector, handler fn, void *context = nullptr);

/**
 * @brief Changes how the CPU enters a vector. Without this it is an interrupt gate that stays on
 * the current stack.
 */
void set_gate(u8 vector, gate_type type, tss::interrupt_stack stack);

/**
 * @brief Points this core at the table.
 */
void load();

struct component : kernel::init::component<component, kernel::init::no_resource> {
    static constexpr auto *name = "IDT";

    static kernel::init::init_result point_at_stubs();

    template <typename View>
    static kernel::init::init_result init(View /*unused*/)
    {
        return point_at_stubs();
    }
};

struct core_component
    : kernel::init::component<
          core_component, kernel::init::no_resource, kernel::arch::x86_64::idt::component,
          kernel::arch::x86_64::gdt::core_component> {
    using scope = kernel::init::per_core;
    static constexpr auto *name = "IDT_CORE";

    template <typename View>
    static kernel::init::init_result init(View /*unused*/)
    {
        load();
        return kernel::core::Ok();
    }
};

}  // namespace kernel::arch::x86_64::idt

#endif  // DOOM_OS_ARCH_X86_64_IDT_IDT_HPP_
