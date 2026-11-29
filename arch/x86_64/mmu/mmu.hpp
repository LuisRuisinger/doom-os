#ifndef DOOM_OS_ARCH_X86_64_MMU_MMU_HPP_
#define DOOM_OS_ARCH_X86_64_MMU_MMU_HPP_

#include "arch/common/mmu/radix_tree.hpp"
#include "arch/x86_64/low_memory/low_memory.hpp"
#include "arch/x86_64/mmu/paging.hpp"
#include "arch/x86_64/mmu/tlb.hpp"
#include "config/layout.h"
#include "kernel/boot/boot_info.hpp"
#include "kernel/core/cast.hpp"
#include "kernel/core/result.hpp"
#include "kernel/core/types.hpp"
#include "kernel/init/component.hpp"
#include "kernel/mm/memblock.hpp"
#include "kernel/mm/page.hpp"

extern "C" char kernel_physical_start[];
extern "C" char kernel_physical_end[];

namespace kernel::arch::x86_64::mmu {

using kernel::core::Result;
using kernel::core::uptr;
using kernel::mm::mm_error;

inline constexpr vaddr_t DIRECT_MAP_BASE = DOOM_OS_DIRECT_MAP_BASE;
inline constexpr u64     DIRECT_MAP_SIZE = DOOM_OS_DIRECT_MAP_SIZE;
inline constexpr vaddr_t MMIO_MAP_BASE = DOOM_OS_MMIO_MAP_BASE;
inline constexpr u64     MMIO_MAP_SIZE = DOOM_OS_MMIO_MAP_SIZE;
inline constexpr vaddr_t VMALLOC_BASE = DOOM_OS_VMALLOC_BASE;
inline constexpr u64     VMALLOC_SIZE = DOOM_OS_VMALLOC_SIZE;

[[nodiscard]] paddr_t direct_map_end();

[[nodiscard]] inline void *phy_to_vrt(paddr_t phys)
{
    return phys < direct_map_end() ? (DIRECT_MAP_BASE + phys) as(void *) : nullptr;
}

struct kernel_env {
    [[nodiscard]] static u64 *at(paddr_t phys)
    {
        return (DIRECT_MAP_BASE + phys) as(u64 *);
    }

    [[nodiscard]] static Result<paddr_t, mm_error> alloc_table();
    static void free_table(paddr_t phys);

    static void replace(u64 &slot, u64 entry, vaddr_t va)
    {
        const u64 old = slot;

        slot = entry;

        if (paging::present(old))
            tlb::flush(va);
    }
};

static_assert(kernel::arch::common::mmu::page_env<kernel_env>);

using address_space = kernel::arch::common::mmu::radix_tree<paging, kernel_env>;

[[nodiscard]] address_space &kernel_space();

struct component
    : kernel::init::component<
          component, kernel::init::no_resource, kernel::boot::boot_info::component,
          kernel::mm::memblock::component, kernel::arch::x86_64::low_memory::component> {
    static constexpr auto *name = "MMU";

    static kernel::init::init_result init_kernel_space();

    template <typename View>
    static kernel::init::init_result init(View /*unused*/)
    {
        return init_kernel_space();
    }
};

struct core_component
    : kernel::init::component<
          core_component, kernel::init::no_resource, kernel::arch::x86_64::mmu::component> {
    using scope = kernel::init::per_core;
    static constexpr auto *name = "MMU_CORE";

    static kernel::init::init_result init_core();

    template <typename View>
    static kernel::init::init_result init(View /*unused*/)
    {
        return init_core();
    }
};

}  // namespace kernel::arch::x86_64::mmu

#endif  // DOOM_OS_ARCH_X86_64_MMU_MMU_HPP_
