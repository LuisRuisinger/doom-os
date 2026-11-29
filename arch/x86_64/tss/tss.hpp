#ifndef DOOM_OS_ARCH_X86_64_TSS_TSS_HPP_
#define DOOM_OS_ARCH_X86_64_TSS_TSS_HPP_

#include "arch/x86_64/cpu/cpu.hpp"
#include "arch/x86_64/cpu/per_core.hpp"
#include "config/layout.h"
#include "kernel/core/types.hpp"
#include "kernel/init/component.hpp"

namespace kernel::arch::x86_64::tss {

using kernel::core::u16;
using kernel::core::u32;
using kernel::core::u64;
using kernel::core::u8;
using kernel::core::usize;

static constexpr u8 PRIVILEGE_STACK_COUNT = 3;
static constexpr u8 INTERRUPT_STACK_COUNT = 7;
static constexpr u8 NO_INTERRUPT_STACK = 0;

static constexpr usize IST_STACK_SIZE = DOOM_OS_IST_STACK_SIZE;

enum class interrupt_stack : u8 {
    NONE = 0,
    DOUBLE_FAULT = 1,
    NMI = 2,
    MACHINE_CHECK = 3,
    IST4 = 4,
    IST5 = 5,
    IST6 = 6,
    IST7 = 7,
};

struct [[gnu::packed]] segment {
    u32 reserved0;
    u64 rsp[PRIVILEGE_STACK_COUNT];
    u64 reserved1;
    u64 ist[INTERRUPT_STACK_COUNT];
    u64 reserved2;
    u16 reserved3;
    u16 io_map_base;
};

static_assert(sizeof(segment) == 104);
static_assert(__builtin_offsetof(segment, rsp) == 4);
static_assert(__builtin_offsetof(segment, ist) == 36);
static_assert(__builtin_offsetof(segment, io_map_base) == 102);

static constexpr u16 IO_MAP_DISABLED_BASE = sizeof(segment);

struct ist_tops {
    u64 double_fault;
    u64 nmi;
    u64 machine_check;
};

void provide_ist(cpu::core core, ist_tops tops);

class state {
    segment layout_m{};

public:
    void clear();

    bool set_privilege_stack(u8 privilege_level, u64 stack_top);
    bool set_interrupt_stack(interrupt_stack stack, u64 stack_top);

    [[nodiscard]] u64 interrupt_stack_top(interrupt_stack stack) const;
    [[nodiscard]] const segment &layout() const;
    [[nodiscard]] u64 base() const;

    static constexpr u16 limit()
    {
        return sizeof(segment) - 1;
    }
};

struct core_component : kernel::init::component<core_component, state> {
    using scope = kernel::init::per_core;
    static constexpr auto *name = "TSS";

    static kernel::init::init_result init_tss(state &self, cpu::core this_core);

    template <typename View>
    static kernel::init::init_result init(View view)
    {
        return init_tss(own(view), context(view));
    }

    [[nodiscard]] static const state &of(cpu::core this_core);
};

}  // namespace kernel::arch::x86_64::tss

#endif  // DOOM_OS_ARCH_X86_64_TSS_TSS_HPP_
