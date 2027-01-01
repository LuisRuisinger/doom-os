#include "arch/x86_64/mmu/mmu.hpp"

#include <algorithm>

#include "arch/x86_64/cpu/boot_stack.hpp"
#include "arch/x86_64/cpu/cpu.hpp"
#include "arch/x86_64/cpu/registers.hpp"
#include "arch/x86_64/mmu/address_space.hpp"
#include "kernel/boot/boot_info.hpp"
#include "kernel/core/cast.hpp"
#include "kernel/core/utils/array.hpp"
#include "kernel/core/utils/bits.hpp"
#include "kernel/mm/memblock.hpp"

namespace kernel::arch::x86_64::mmu {

namespace {

using kernel::core::Err;
using kernel::core::Ok;
using kernel::core::u32;
using kernel::core::utils::align_down;
using kernel::core::utils::align_up;
using kernel::core::utils::array;
using kernel::init::init_error;

constexpr vaddr_t KERNEL_BASE = DOOM_OS_KERNEL_VMA;

constexpr u64 PAGE_4K = bytes_in(page_size::SIZE_4K);
constexpr u64 PAGE_2M = bytes_in(page_size::SIZE_2M);
constexpr u64 PAGE_1G = bytes_in(page_size::SIZE_1G);
constexpr u64 PML4_SPAN = PT_SPAN(paging, paging::LEVELS - 1);

constexpr u32 CPUID_EXTENDED = 0x80000000;
constexpr u32 EDX_GLOBAL_PAGES = u32{1} << 13;
constexpr u32 EDX_NO_EXECUTE = u32{1} << 20;
constexpr u32 EDX_GIB_PAGES = u32{1} << 26;

static_assert(KERNEL_BASE % PAGE_1G == 0);
static_assert(DIRECT_MAP_BASE % PML4_SPAN == 0 && DIRECT_MAP_SIZE % PAGE_2M == 0);
static_assert(MMIO_MAP_BASE % PML4_SPAN == 0 && MMIO_MAP_BASE >= DIRECT_MAP_BASE + DIRECT_MAP_SIZE);
static_assert(VMALLOC_BASE % PML4_SPAN == 0 && VMALLOC_BASE >= MMIO_MAP_BASE + MMIO_MAP_SIZE);
static_assert(KERNEL_BASE >= VMALLOC_BASE + VMALLOC_SIZE);

struct alignas(PAGE_4K) table {
    array<u64, paging::ENTRIES> entries;
};

table m_pml4{};

paddr_t m_direct_end = DOOM_OS_EARLY_MAP_SIZE;

extern "C" char kernel_end[];
extern "C" char __text_start[];
extern "C" char __rodata_start[];
extern "C" char __data_rel_ro_start[];

struct section {
    const char *first;
    const char *last;
    page_prot   prot;
};

struct memblock_tables {
    [[nodiscard]] static Result<paddr_t, mm_error> alloc_table()
    {
        return kernel::mm::memblock::alloc(PAGE_4K);
    }
};

// Fills m_pml4 and returns the end of the direct map.
[[nodiscard]] Result<paddr_t, mm_error> map_kernel()
{
    const address_space<memblock_tables> space{kernel_root()};

    paddr_t direct_end = 0;

    for (const auto &region : kernel::boot::boot_info::current().memory_map) {
        if (region.kind == kernel::boot::memory_kind::DEFECTIVE || region.length == 0 ||
            region.base >= DIRECT_MAP_SIZE)
            continue;

        const u64  length = std::min(region.length, DIRECT_MAP_SIZE - region.base);
        const auto first = align_down<paddr_t>(region.base, PAGE_2M);
        const auto last = align_up<paddr_t>(region.base + length, PAGE_2M);

        KTRY(space.map(
            DIRECT_MAP_BASE + first,
            first,
            last - first,
            page_size::SIZE_2M,
            page_prot::KERNEL_DATA));

        direct_end = std::max(direct_end, last);
    }

    const array<section, 3> image{
        section{.first = __text_start,        .last = __rodata_start, .prot = page_prot::KERNEL_TEXT},
        section{
                .first = __rodata_start,
                .last = __data_rel_ro_start,
                .prot = page_prot::KERNEL_RODATA                                                    },
        section{.first = __data_rel_ro_start, .last = kernel_end,     .prot = page_prot::KERNEL_DATA},
    };

    for (const auto &[first, last, prot] : image) {
        const auto va = first as(vaddr_t);
        const auto            length = align_up<u64>((last as(vaddr_t)) - va, PAGE_4K);

        KTRY(space.map(va, va - KERNEL_BASE, length, page_size::SIZE_2M, prot));
    }

    for (const char *guard : array<const char *, 4>{
             boot_stack_guard,
             boot_ist_double_fault_guard,
             boot_ist_nmi_guard,
             boot_ist_machine_check_guard,
         })
        KTRY(space.hide(guard as(vaddr_t), PAGE_4K));

    return Ok(direct_end);
}

}  // namespace

void *phy_to_vrt(paddr_t phys)
{
    return phys < m_direct_end ? (DIRECT_MAP_BASE + phys) as(void *) : nullptr;
}

paddr_t kernel_root()
{
    return (&m_pml4 as(vaddr_t)) - KERNEL_BASE;
}

kernel::init::init_result component::init_kernel_space()
{
    const u32 basic = cpu::cpuid(1).edx;
    const u32 extended =
        cpu::cpuid(CPUID_EXTENDED).eax > CPUID_EXTENDED ? cpu::cpuid(CPUID_EXTENDED + 1).edx : 0;

    m_features = {
        .no_execute = (extended & EDX_NO_EXECUTE) != 0,
        .global_pages = (basic & EDX_GLOBAL_PAGES) != 0,
        .gib_pages = (extended & EDX_GIB_PAGES) != 0,
    };

    kernel::mm::memblock::remove(DIRECT_MAP_SIZE, ~paddr_t{0} - DIRECT_MAP_SIZE);

    const auto direct_end = map_kernel();

    // Mapped here because the VMM depends on the LAPIC, not the other way round.
    const address_space<memblock_tables> space{kernel_root()};
    const paddr_t lapic = cpu::read_msr(cpu::MSR_APIC_BASE) & cpu::APIC_BASE_ADDRESS;

    if (direct_end.is_err() ||
        space.map(MMIO_MAP_BASE + lapic, lapic, PAGE_4K, page_size::SIZE_4K, page_prot::MMIO)
            .is_err())
        return Err(init_error::NO_USABLE_MEMORY);

    if (m_features.no_execute)
        cpu::write_msr(cpu::MSR_EFER, cpu::read_msr(cpu::MSR_EFER) | cpu::EFER_NO_EXECUTE_ENABLE);

    cpu::write_cr3(kernel_root());  // CR4.PGE is still off, so this empties the TLB
    m_direct_end = direct_end.unwrap_ref();
    kernel::mm::memblock::set_limit(m_direct_end);

    return Ok();
}

kernel::init::init_result core_component::init_core()
{
    if (m_features.no_execute && (cpu::read_msr(cpu::MSR_EFER) & cpu::EFER_NO_EXECUTE_ENABLE) == 0)
        return Err(init_error::HARDWARE_UNSUPPORTED);

    if (m_features.global_pages)
        cpu::write_cr4(cpu::read_cr4() | cpu::CR4_PAGE_GLOBAL_ENABLE);

    cpu::write_cr0(cpu::read_cr0() | cpu::CR0_WRITE_PROTECT);

    return Ok();
}

}  // namespace kernel::arch::x86_64::mmu
