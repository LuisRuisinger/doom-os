#ifndef DOOM_OS_ARCH_X86_64_CPU_PER_CORE_HPP_
#define DOOM_OS_ARCH_X86_64_CPU_PER_CORE_HPP_

#include "arch/x86_64/cpu/cpu.hpp"
#include "kernel/core/utils/array.hpp"
#include "kernel/init/component.hpp"

namespace kernel::arch::x86_64::cpu {

template <typename Component>
class per_core_slots {
    static inline constinit kernel::core::utils::array<typename Component::resource, MAX_CORE_COUNT>
        values_m{};

    friend struct kernel::init::resource_binding<Component, core>;
    friend Component;
};

}  // namespace kernel::arch::x86_64::cpu

namespace kernel::init {

template <typename Component>
    requires per_core_scope<Component>
struct resource_binding<Component, kernel::arch::x86_64::cpu::core> {
    static typename Component::resource &get(kernel::arch::x86_64::cpu::core &this_core)
    {
        return kernel::arch::x86_64::cpu::per_core_slots<Component>::values_m[this_core.logical_id];
    }
};

}  // namespace kernel::init

#endif  // DOOM_OS_ARCH_X86_64_CPU_PER_CORE_HPP_
