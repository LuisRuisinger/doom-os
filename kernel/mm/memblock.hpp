#ifndef DOOM_OS_KERNEL_MM_MEMBLOCK_HPP_
#define DOOM_OS_KERNEL_MM_MEMBLOCK_HPP_

#include <span>

#include "kernel/boot/boot_info.hpp"
#include "kernel/core/result.hpp"
#include "kernel/core/types.hpp"
#include "kernel/init/component.hpp"
#include "kernel/mm/page.hpp"

namespace kernel::mm::memblock {

using kernel::core::paddr_t;
using kernel::core::Result;
using kernel::core::u64;

struct region {
    paddr_t base;
    u64     length;

    [[nodiscard]] constexpr paddr_t end() const
    {
        return base + length;
    }
};

[[nodiscard]] Result<paddr_t, mm_error> alloc(
    u64 bytes, u64 alignment = FRAME_SIZE, paddr_t min = 0, paddr_t max = ~paddr_t{0});
void free(paddr_t base, u64 bytes);

[[nodiscard]] Result<void, mm_error> reserve(paddr_t base, u64 length);

void remove(paddr_t base, u64 bytes);
void set_limit(paddr_t limit);

[[nodiscard]] paddr_t end();
[[nodiscard]] std::span<const region> memory();
[[nodiscard]] std::span<const region> reserved();

void retire();

struct component : kernel::init::component<
                       component, kernel::init::no_resource, kernel::boot::boot_info::component> {
    static constexpr auto *name = "MEMBLOCK";

    static kernel::init::init_result init_lists();

    template <typename View>
    static kernel::init::init_result init(View /*unused*/)
    {
        return init_lists();
    }
};

}  // namespace kernel::mm::memblock

#endif  // DOOM_OS_KERNEL_MM_MEMBLOCK_HPP_
