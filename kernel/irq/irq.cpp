#include "kernel/irq/irq.hpp"

#include <algorithm>
#include <initializer_list>

#include "arch/x86_64/idt/idt.hpp"
#include "kernel/core/cast.hpp"
#include "kernel/core/utils/array.hpp"
#include "kernel/debug/kprint.hpp"
#include "kernel/sync/atomic.hpp"
#include "kernel/sync/ranked_lock.hpp"

namespace kernel::irq {

namespace {

namespace idt = kernel::arch::x86_64::idt;

using kernel::arch::x86_64::cpu::core;
using kernel::core::Err;
using kernel::core::i32;
using kernel::core::Ok;
using kernel::core::utils::array;
using kernel::sync::atomic;
using kernel::sync::irq_guard;
using lock_guard = kernel::sync::guard<component>;

constexpr int LOWEST_CLASS = 2;
constexpr int HIGHEST_CLASS = 15;
constexpr int CLASS_SIZE = 16;

constinit component::lock m_lock;

constinit array<desc, VECTOR_COUNT>         m_descs{};
constinit array<atomic<bool>, VECTOR_COUNT> m_warned{};

void (*m_send_eoi)() = nullptr;

void deliver(core /*unused*/, idt::frame & /*unused*/, void *context)
{
    const auto &bound = *static_cast<const desc *>(context);
    bound.handler(bound.context);

    if (bound.eoi_on_return)
        m_send_eoi();
}

// Needs its EOI too, or the controller holds back everything of the same or a lower class.
void unhandled(core /*unused*/, idt::frame &frame, void * /*unused*/)
{
    if (!m_warned[frame.vector - FIRST_VECTOR].exchange(true))
        KPRINTLN("[irq] nobody requested vector {}", frame.vector);

    m_send_eoi();
}

irq_result install(u8 vector, handler_fn handler, void *context, const char *name, eoi policy)
{
    desc &slot = m_descs[vector - FIRST_VECTOR];
    slot.handler = handler;
    slot.context = context;
    slot.vector = vector;
    slot.eoi_on_return = (policy == eoi::AUTO);
    slot.name = name;

    idt::bind(vector, deliver, &slot);
    return Ok(&slot);
}

}  // namespace

kernel::init::init_result component::bind_vectors()
{
    for (u16 i = 0; i < VECTOR_COUNT; ++i)
        idt::bind((FIRST_VECTOR + i) as(u8), unhandled);

    return Ok();
}

void set_eoi(void (*send)())
{
    m_send_eoi = send;
}

irq_result request(u8 priority_class, handler_fn handler, void *ctx, const char *name)
{
    const irq_guard  irq;
    const lock_guard guard(irq, m_lock);
    const i32        prio = std::clamp<int>(priority_class, LOWEST_CLASS, HIGHEST_CLASS);

    for (i32 i = 0; i <= HIGHEST_CLASS - LOWEST_CLASS; ++i) {
        for (const i32 c : {prio - i, prio + i}) {
            if (c < LOWEST_CLASS || c > HIGHEST_CLASS)
                continue;

            for (int vector = c * CLASS_SIZE; vector < (c + 1) * CLASS_SIZE; ++vector)
                if (m_descs[vector - FIRST_VECTOR].handler == nullptr)
                    return install(vector as(u8), handler, ctx, name, eoi::AUTO);
        }
    }

    return Err(error::EXHAUSTED);
}

irq_result reserve(u8 vector, handler_fn handler, void *context, const char *name, eoi policy)
{
    const irq_guard  irq;
    const lock_guard guard(irq, m_lock);

    if (vector < FIRST_VECTOR || m_descs[vector - FIRST_VECTOR].handler != nullptr)
        return Err(error::BUSY);

    return install(vector, handler, context, name, policy);
}

void release(desc &bound)
{
    const irq_guard  irq;
    const lock_guard guard(irq, m_lock);

    idt::bind(bound.vector, unhandled);
    bound = desc{};
}

}  // namespace kernel::irq
