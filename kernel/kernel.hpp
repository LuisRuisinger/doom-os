#ifndef DOOM_OS_KERNEL_KERNEL_HPP_
#define DOOM_OS_KERNEL_KERNEL_HPP_

#include "arch/x86_64/cpu/cpu.hpp"

namespace kernel {

[[noreturn]] void kernel_main();

[[nodiscard]] bool kernel_ap_main(kernel::arch::x86_64::cpu::core core);

}  // namespace kernel

#endif  // DOOM_OS_KERNEL_KERNEL_HPP_
