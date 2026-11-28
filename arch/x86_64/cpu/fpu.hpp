#ifndef DOOM_OS_ARCH_X86_64_CPU_FPU_HPP_
#define DOOM_OS_ARCH_X86_64_CPU_FPU_HPP_

#include "kernel/init/component.hpp"

namespace kernel::arch::x86_64::cpu {

struct fpu_component : kernel::init::component<fpu_component, kernel::init::no_resource> {
    using scope = kernel::init::per_core;
    static constexpr auto *name = "FPU";

    static kernel::init::init_result init_fpu();

    template <typename View>
    static kernel::init::init_result init(View /*unused*/)
    {
        return init_fpu();
    }
};

}  // namespace kernel::arch::x86_64::cpu

#endif  // DOOM_OS_ARCH_X86_64_CPU_FPU_HPP_
