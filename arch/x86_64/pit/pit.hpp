#ifndef DOOM_OS_ARCH_X86_64_PIT_PIT_HPP_
#define DOOM_OS_ARCH_X86_64_PIT_PIT_HPP_

#include "kernel/core/types.hpp"

namespace kernel::arch::x86_64::pit {

using kernel::core::u16;
using kernel::core::u64;

inline constexpr u64 FREQUENCY = 1193182;

void arm_one_shot(u16 ticks);
[[nodiscard]] bool expired();

}  // namespace kernel::arch::x86_64::pit

#endif  // DOOM_OS_ARCH_X86_64_PIT_PIT_HPP_
