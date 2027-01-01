#ifndef DOOM_OS_KERNEL_IRQ_IRQ_HPP_
#define DOOM_OS_KERNEL_IRQ_IRQ_HPP_

#include "arch/x86_64/idt/idt.hpp"
#include "kernel/core/result.hpp"
#include "kernel/core/types.hpp"
#include "kernel/init/component.hpp"

/**
 * @brief Hands out interrupt vectors and calls their handlers.
 *
 * A driver requests a vector, then programs its device to send vector_of() the result. It sees
 * neither the IDT nor the interrupt controller. The controller registers how to acknowledge an
 * interrupt with set_eoi(), so this layer doesn't know the controller either.
 */
namespace kernel::irq {

using kernel::core::u16;
using kernel::core::u8;

inline constexpr u8  FIRST_VECTOR = 32;  // the ones below are CPU exceptions
inline constexpr u16 VECTOR_COUNT = 224;

using handler_fn = void (*)(void *context);

/**
 * @brief Who acknowledges the interrupt: this layer after the handler returns, or nobody.
 */
enum class eoi : u8 {
    AUTO,
    NONE,
};

enum class error : u8 {
    EXHAUSTED,
    BUSY,
};

struct desc {
    handler_fn  handler;  // null if the vector is free
    void       *context;
    u8          vector;
    bool        eoi_on_return;
    const char *name;
};

using irq_result = kernel::core::Result<desc *, error>;

struct component : kernel::init::component<
                       component, kernel::init::no_resource, kernel::arch::x86_64::idt::component> {
    static constexpr auto *name = "IRQ";

    static kernel::init::init_result bind_vectors();

    template <typename View>
    static kernel::init::init_result init(View /*unused*/)
    {
        return bind_vectors();
    }
};

/**
 * @brief Registers how to acknowledge an interrupt. Called by the interrupt controller, before any
 * interrupt can arrive.
 */
void set_eoi(void (*send)());

/**
 * @brief Takes any free vector.
 *
 * @param priority_class Upper 4 bits of the vector, 2 to 15. The CPU delivers higher classes first.
 *                       If the class is full, the nearest one with a free vector is used.
 * @param handler Called on the core that gets the interrupt, with interrupts off.
 * @param context Passed to the handler.
 * @return The descriptor, or EXHAUSTED.
 */
irq_result request(u8 priority_class, handler_fn handler, void *ctx, const char *name);

/**
 * @brief Takes one specific vector, for hardware that dictates it.
 *
 * @return The descriptor, or BUSY if the vector is taken or belongs to an exception.
 */
irq_result reserve(
    u8 vector, handler_fn handler, void *context, const char *name, eoi policy = eoi::AUTO);

/**
 * @brief Gives a vector back.
 *
 * @pre The device no longer sends it, and no core is still running its handler.
 */
void release(desc &bound);

[[nodiscard]] inline u8 vector_of(const desc &bound)
{
    return bound.vector;
}

}  // namespace kernel::irq

#endif  // DOOM_OS_KERNEL_IRQ_IRQ_HPP_
