#ifndef DOOM_OS_ARCH_X86_64_LOW_MEMORY_LOW_MEMORY_HPP_
#define DOOM_OS_ARCH_X86_64_LOW_MEMORY_LOW_MEMORY_HPP_

#include "kernel/core/types.hpp"
#include "kernel/init/component.hpp"
#include "kernel/mm/memblock.hpp"
#include "kernel/mm/page.hpp"

namespace kernel::arch::x86_64::low_memory {

using kernel::core::paddr_t;
using kernel::core::u64;

inline constexpr paddr_t LOW_MEMORY_END = 0x100000;
inline constexpr u64     REAL_MODE_AREA_SIZE = 4 * kernel::mm::FRAME_SIZE;

struct real_mode_area {
    paddr_t base;
    u64     length;
};

struct component
    : kernel::init::component<component, real_mode_area, kernel::mm::memblock::component> {
    using scope = kernel::init::global;
    static constexpr auto *name = "LOW_MEMORY";

    static kernel::init::init_result init_low_memory(real_mode_area &area);

    template <typename View>
    static kernel::init::init_result init(View view)
    {
        return init_low_memory(own(view));
    }
};

}  // namespace kernel::arch::x86_64::low_memory

#endif  // DOOM_OS_ARCH_X86_64_LOW_MEMORY_LOW_MEMORY_HPP_
