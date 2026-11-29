#include "arch/x86_64/smp/trampoline.hpp"

#include "arch/x86_64/cpu/registers.hpp"
#include "kernel/mm/page.hpp"

extern "C" const char smp_trampoline_start[];
extern "C" const char smp_trampoline_end[];
extern "C" const char smp_trampoline_efer[];
extern "C" const char smp_trampoline_kernel_cr3[];
extern "C" const char smp_trampoline_stack_top[];
extern "C" const char smp_trampoline_startup_cr3[];
extern "C" const char smp_trampoline_logical_id[];

namespace kernel::arch::x86_64::smp {

namespace {

using kernel::arch::x86_64::mmu::paging;
using kernel::core::Err;
using kernel::core::Ok;
using kernel::core::usize;
using kernel::init::init_error;

constexpr u64 PAGE = kernel::mm::FRAME_SIZE;
constexpr u64 PML4_OFFSET = 1 * PAGE;
constexpr u64 PDPT_OFFSET = 2 * PAGE;
constexpr u64 PD_OFFSET = 3 * PAGE;
constexpr u64 AREA_SIZE = 4 * PAGE;

constexpr usize FIRST_KERNEL_SLOT = paging::ENTRIES / 2;

constexpr u64 EFER_LONG_MODE_ACTIVE = u64{1} << 10;

template <typename T>
void store(u8 *window, const char *field, T value)
{
    __builtin_memcpy(window + (field - smp_trampoline_start), &value, sizeof(T));
}

}  // namespace

void trampoline::prepare(u32 logical_id, u64 stack_top) const
{
    store<u64>(window_m, smp_trampoline_stack_top, stack_top);
    store<u32>(window_m, smp_trampoline_logical_id, logical_id);
}

kernel::init::init_result trampoline_component::install(
    trampoline &self, const kernel::arch::x86_64::low_memory::real_mode_area &area)
{
    const auto code_size = (smp_trampoline_end - smp_trampoline_start) as(usize);

    if (area.length < AREA_SIZE || code_size > PAGE)
        return Err(init_error::CAPACITY_EXCEEDED);

    auto *window = mmu::phy_to_vrt(area.base) as(u8 *);

    if (window == nullptr)
        return Err(init_error::NO_USABLE_MEMORY);

    __builtin_memset(window, 0, AREA_SIZE);
    __builtin_memcpy(window, smp_trampoline_start, code_size);

    auto       *pml4 = (window + PML4_OFFSET) as(u64 *);
    auto       *pdpt = (window + PDPT_OFFSET) as(u64 *);
    auto       *pd = (window + PD_OFFSET) as(u64 *);
    const auto *kernel_pml4 = mmu::phy_to_vrt(mmu::kernel_space().root()) as(const u64 *);

    pml4[0] = (area.base + PDPT_OFFSET) | paging::PRESENT | paging::WRITABLE;
    pdpt[0] = (area.base + PD_OFFSET) | paging::PRESENT | paging::WRITABLE;
    pd[0] = paging::PRESENT | paging::WRITABLE | paging::LARGE;

    for (usize slot = FIRST_KERNEL_SLOT; slot < paging::ENTRIES; ++slot)
        pml4[slot] = kernel_pml4[slot];

    store<u32>(window, smp_trampoline_startup_cr3, (area.base + PML4_OFFSET) as(u32));
    store<u64>(window, smp_trampoline_efer, cpu::read_msr(cpu::MSR_EFER) & ~EFER_LONG_MODE_ACTIVE);
    store<u64>(window, smp_trampoline_kernel_cr3, cpu::read_cr3());

    self.window_m = window;
    self.base_m = area.base;

    return Ok();
}

}  // namespace kernel::arch::x86_64::smp
