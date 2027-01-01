#include "arch/x86_64/idt/idt.hpp"

#include "kernel/core/cast.hpp"
#include "kernel/core/utils/array.hpp"
#include "kernel/debug/kpanic.hpp"

namespace kernel::arch::x86_64::idt {

extern "C" void (*const x86_64_idt_stub_table[VECTOR_COUNT])();

namespace {

using kernel::core::u32;
using kernel::core::u64;
using kernel::core::utils::array;

// Intel SDM 3A, 7.14.1
struct [[gnu::packed]] entry {
    u16 offset_low;
    u16 selector;
    u8  ist;
    u8  type_attributes;
    u16 offset_mid;
    u32 offset_high;
    u32 reserved;
};

struct [[gnu::packed]] pointer {
    u16 limit;
    u64 base;
};

static_assert(sizeof(entry) == 16);
static_assert(sizeof(pointer) == 10);

struct binding {
    handler fn;
    void   *context;
};

alignas(16) constinit array<entry, VECTOR_COUNT> m_entries{};  // read by the CPU
constinit array<binding, VECTOR_COUNT> m_bindings{};           // read by the dispatch below

}  // namespace

void bind(u8 vector, handler fn, void *context)
{
    m_bindings[vector] = {.fn = fn, .context = context};
}

void set_gate(u8 vector, gate_type type, tss::interrupt_stack stack)
{
    m_entries[vector].type_attributes = type as(u8);
    m_entries[vector].ist = stack            as(u8);
}

void load()
{
    const pointer table{.limit = sizeof(m_entries) - 1, .base = m_entries.data() as(u64)};

    asm volatile("lidt %0" : : "m"(table));
}

kernel::init::init_result component::point_at_stubs()
{
    for (u16 vector = 0; vector < VECTOR_COUNT; ++vector) {
        const auto stub = x86_64_idt_stub_table[vector] as(u64);

        m_entries[vector] = {
            .offset_low = stub as(u16),
            .selector = gdt::table::kernel_code_selector(),
            .ist = tss::interrupt_stack::NONE       as(u8),
            .type_attributes = gate_type::INTERRUPT as(u8),
            .offset_mid = (stub >> 16) as(u16),
            .offset_high = (stub >> 32) as(u32),
            .reserved = 0,
        };
    }

    return kernel::core::Ok();
}

extern "C" void x86_64_idt_dispatch(frame &interrupted)
{
    const auto [fn, context] = m_bindings[interrupted.vector];

    if (fn == nullptr)
        KPANIC("[idt] no handler for vector {}", interrupted.vector);

    fn(cpu::core{cpu::current_core()}, interrupted, context);
}

}  // namespace kernel::arch::x86_64::idt
