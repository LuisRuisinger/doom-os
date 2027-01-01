#ifndef DOOM_OS_KERNEL_MM_PMM_HPP_
#define DOOM_OS_KERNEL_MM_PMM_HPP_

#include "arch/x86_64/mmu/mmu.hpp"
#include "kernel/core/result.hpp"
#include "kernel/core/types.hpp"
#include "kernel/init/component.hpp"
#include "kernel/mm/memblock.hpp"
#include "kernel/mm/page.hpp"
#include "kernel/sync/ranked_lock.hpp"

namespace kernel::mm::pmm {

using kernel::core::paddr_t;
using kernel::core::Result;

struct component : kernel::init::component<
                       component, kernel::init::no_resource, kernel::mm::memblock::component,
                       kernel::arch::x86_64::mmu::component> {
    static constexpr auto *name = "PMM";

    static kernel::init::init_result init_allocator();

    template <typename View>
    static kernel::init::init_result init(View /*unused*/)
    {
        return init_allocator();
    }
};

using permit = component::permit;

[[nodiscard]] Result<paddr_t, mm_error> alloc(permit ctx, page_size size = page_size::SIZE_4K);
void free(permit ctx, page_size size, paddr_t base);

}  // namespace kernel::mm::pmm

#endif  // DOOM_OS_KERNEL_MM_PMM_HPP_
