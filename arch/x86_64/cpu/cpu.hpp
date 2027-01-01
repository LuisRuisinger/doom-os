#ifndef DOOM_OS_ARCH_X86_64_CPU_CPU_HPP_
#define DOOM_OS_ARCH_X86_64_CPU_CPU_HPP_

#include <cstddef>

#include "kernel/core/types.hpp"

namespace kernel::arch::x86_64::cpu {

using kernel::core::u32;
using kernel::core::u64;
using kernel::core::usize;

static constexpr u32 MAX_CORE_COUNT = 64;
static constexpr u32 BSP_LOGICAL_ID = 0;

inline constexpr usize CACHE_LINE_SIZE = 64;

inline constexpr u64 RFLAGS_INTERRUPT_ENABLE = u64{1} << 9;

struct core {
    u32 logical_id;
};

struct alignas(CACHE_LINE_SIZE) core_block {
    core_block *self;
    u32         logical_id;
};

core enter_core(u32 logical_id);

[[nodiscard]] inline u32 current_core()
{
    u32 logical_id;
    asm volatile("movl %%gs:%c1, %0" : "=r"(logical_id) : "i"(offsetof(core_block, logical_id)));

    return logical_id;
}

struct cpuid_result {
    u32 eax;
    u32 ebx;
    u32 ecx;
    u32 edx;
};

[[nodiscard]] inline cpuid_result cpuid(u32 leaf, u32 subleaf = 0)
{
    cpuid_result result;
    asm volatile("cpuid"
                 : "=a"(result.eax), "=b"(result.ebx), "=c"(result.ecx), "=d"(result.edx)
                 : "a"(leaf), "c"(subleaf));

    return result;
}

inline void relax()
{
    asm volatile("pause");
}

[[nodiscard]] inline bool interrupts_enabled()
{
    u64 rflags;
    asm volatile("pushfq; popq %0" : "=r"(rflags) : : "memory");

    return (rflags & RFLAGS_INTERRUPT_ENABLE) != 0;
}

inline void disable_interrupts()
{
    asm volatile("cli" : : : "memory");
}

inline void enable_interrupts()
{
    asm volatile("sti" : : : "memory");
}

// Sleeps, but answers interrupts.
[[noreturn]] inline void idle()
{
    for (;;)
        asm volatile("sti; hlt");
}

[[noreturn]] inline void halt()
{
    for (;;)
        asm volatile("cli; hlt");
}

}  // namespace kernel::arch::x86_64::cpu

#endif  // DOOM_OS_ARCH_X86_64_CPU_CPU_HPP_
