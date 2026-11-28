#ifndef DOOM_OS_ARCH_X86_64_CPU_CPU_HPP_
#define DOOM_OS_ARCH_X86_64_CPU_CPU_HPP_

#include "kernel/core/types.hpp"

namespace kernel::arch::x86_64::cpu {

using kernel::core::u32;

static constexpr u32 MAX_CORE_COUNT = 64;
static constexpr u32 BSP_LOGICAL_ID = 0;

struct core {
    u32 logical_id;
};

// BSP only until per-core GS exists.
[[nodiscard]] inline u32 current_core()
{
    return BSP_LOGICAL_ID;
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

[[noreturn]] inline void halt()
{
    for (;;)
        asm volatile("cli; hlt");
}

}  // namespace kernel::arch::x86_64::cpu

#endif  // DOOM_OS_ARCH_X86_64_CPU_CPU_HPP_
