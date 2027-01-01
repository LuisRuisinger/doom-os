#ifndef DOOM_OS_KERNEL_MM_VMM_HPP_
#define DOOM_OS_KERNEL_MM_VMM_HPP_

#include "arch/x86_64/mmu/mmu.hpp"
#include "arch/x86_64/mmu/tlb.hpp"
#include "kernel/core/result.hpp"
#include "kernel/core/types.hpp"
#include "kernel/init/component.hpp"
#include "kernel/mm/page.hpp"
#include "kernel/mm/pmm.hpp"
#include "kernel/sync/ranked_lock.hpp"

namespace kernel::mm::vmm {

using kernel::core::paddr_t;
using kernel::core::Result;
using kernel::core::usize;
using kernel::core::vaddr_t;

[[nodiscard]] inline void *phy_to_vrt(paddr_t pa)
{
    return kernel::arch::x86_64::mmu::phy_to_vrt(pa);
}

struct component : kernel::init::component<
                       component, kernel::init::no_resource, kernel::arch::x86_64::mmu::component,
                       kernel::arch::x86_64::mmu::tlb::component, kernel::mm::pmm::component> {
    static constexpr auto *name = "VMM";

    template <typename View>
    static kernel::init::init_result init(View /*unused*/)
    {
        return kernel::core::Ok();
    }
};

using permit = component::permit;

[[nodiscard]] Result<void *, mm_error> alloc(permit ctx, usize bytes, page_prot prot);

// Unmaps at once, but the address and the frames stay reserved until reclaim().
[[nodiscard]] Result<void, mm_error> free(permit ctx, void *ptr, usize bytes);

// These wait for the other cores, so they take no permit: the caller must not hold any lock.
// Call reclaim() after free(), and after an alloc() that failed.
void reclaim();
[[nodiscard]] Result<void, mm_error> protect(void *ptr, usize bytes, page_prot prot);

[[nodiscard]] Result<mapping, mm_error> vrt_to_phy(permit ctx, vaddr_t va);
[[nodiscard]] Result<volatile void *, mm_error> map_mmio(permit ctx, paddr_t pa, usize bytes);

}  // namespace kernel::mm::vmm

#endif  // DOOM_OS_KERNEL_MM_VMM_HPP_
