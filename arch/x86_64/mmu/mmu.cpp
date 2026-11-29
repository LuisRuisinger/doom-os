#include "arch/x86_64/mmu/mmu.hpp"

#include <algorithm>

#include "arch/x86_64/cpu/boot_stack.hpp"
#include "arch/x86_64/cpu/registers.hpp"
#include "kernel/boot/boot_info.hpp"
#include "kernel/core/cast.hpp"
#include "kernel/core/utils/array.hpp"
#include "kernel/core/utils/bits.hpp"
#include "kernel/mm/memblock.hpp"
#include "kernel/mm/pmm.hpp"

namespace kernel::arch::x86_64::mmu {

namespace {

using kernel::core::Err;
using kernel::core::Ok;
using kernel::core::uptr;
using kernel::core::utils::align_down;
using kernel::core::utils::align_up;
using kernel::core::utils::array;
using kernel::init::init_error;

constexpr vaddr_t KERNEL_BASE = DOOM_OS_KERNEL_VMA;

constexpr u64 PAGE_4K = bytes_in(page_size::SIZE_4K);
constexpr u64 PAGE_2M = bytes_in(page_size::SIZE_2M);
constexpr u64 PAGE_1G = bytes_in(page_size::SIZE_1G);
constexpr u64 PML4_SPAN = u64{1} << 39;

static_assert(KERNEL_BASE % PAGE_1G == 0);
static_assert(DIRECT_MAP_BASE % PML4_SPAN == 0 && DIRECT_MAP_SIZE % PAGE_2M == 0);
static_assert(MMIO_MAP_BASE % PML4_SPAN == 0 && MMIO_MAP_BASE >= DIRECT_MAP_BASE + DIRECT_MAP_SIZE);
static_assert(VMALLOC_BASE % PML4_SPAN == 0 && VMALLOC_BASE >= MMIO_MAP_BASE + MMIO_MAP_SIZE);
static_assert(KERNEL_BASE >= VMALLOC_BASE + VMALLOC_SIZE);

struct alignas(PAGE_4K) table {
    array<u64, paging::ENTRIES> entries;
};

table m_pml4{};
table m_kernel_pdpt{};
table m_kernel_pd{};

address_space m_kernel_space{};
paddr_t       m_direct_end = DOOM_OS_EARLY_MAP_SIZE;

extern "C" char kernel_end[];
extern "C" char __text_start[];
extern "C" char __text_end[];
extern "C" char __rodata_start[];
extern "C" char __rodata_end[];
extern "C" char __data_rel_ro_start[];

[[nodiscard]] paddr_t image_phys(const void *address)
{
    return address as(uptr) - KERNEL_BASE;
}

[[nodiscard]] bool in_image(paddr_t phys)
{
    return phys >= kernel_physical_start as(uptr) && phys < kernel_physical_end as(uptr);
}

[[nodiscard]] paddr_t zeroed(paddr_t phys)
{
    u64 *table = kernel_env::at(phys);

    for (usize i = 0; i < paging::ENTRIES; ++i)
        table[i] = 0;

    return phys;
}

struct boot_env : kernel_env {
    [[nodiscard]] static Result<paddr_t, mm_error> alloc_table()
    {
        return kernel::mm::memblock::alloc(PAGE_4K).map(zeroed);
    }

    static void free_table(paddr_t phys)
    {
        if (!in_image(phys))
            kernel::mm::memblock::free(phys, PAGE_4K);
    }
};

static_assert(kernel::arch::common::mmu::page_env<boot_env>);

using boot_space = kernel::arch::common::mmu::radix_tree<paging, boot_env>;

[[nodiscard]] vaddr_t symbol(const char *address)
{
    return address as(uptr);
}

[[nodiscard]] u64 kernel_window_size()
{
    return align_up<u64>(kernel_physical_end as(uptr), PAGE_2M);
}

void link_tables()
{
    m_pml4.entries[0] = 0;

    m_pml4.entries[paging::index(4, KERNEL_BASE)] = paging::table_entry(image_phys(&m_kernel_pdpt));
    m_kernel_pdpt.entries[paging::index(3, KERNEL_BASE)] =
        paging::table_entry(image_phys(&m_kernel_pd));
}

void fill_2m(table &pd, vaddr_t va, paddr_t pa, u64 length, page_prot prot)
{
    for (u64 offset = 0; offset < length; offset += PAGE_2M)
        pd.entries[paging::index(2, va + offset)] =
            paging::leaf_entry(pa + offset, page_size::SIZE_2M, prot);
}

[[nodiscard]] Result<paddr_t, mm_error> map_direct(
    const boot_space &space, const kernel::boot::info &boot)
{
    paddr_t mapped = 0;

    for (const auto &region : boot.memory_map) {
        if (region.kind == kernel::boot::memory_kind::DEFECTIVE || region.length == 0 ||
            region.base >= DIRECT_MAP_SIZE)
            continue;

        const paddr_t end = region.length > DIRECT_MAP_SIZE - region.base
                                ? DIRECT_MAP_SIZE
                                : region.base + region.length;
        const auto    first = align_down<paddr_t>(region.base, PAGE_2M);
        const auto    last = align_up<paddr_t>(end, PAGE_2M);

        KTRY(space.map_range(
            DIRECT_MAP_BASE + first,
            first,
            last - first,
            page_size::SIZE_2M,
            page_prot::KERNEL_DATA));

        mapped = std::max(mapped, last);
    }

    return Ok(mapped);
}

[[nodiscard]] Result<void, mm_error> protect_region(
    const boot_space &space, const char *first, const char *last, page_prot prot)
{
    const auto start = align_down<vaddr_t>(symbol(first), PAGE_4K);
    const auto end = align_up<vaddr_t>(symbol(last), PAGE_4K);

    return space.protect_range(start, end - start, page_size::SIZE_4K, prot);
}

[[nodiscard]] Result<void, mm_error> protect_image(const boot_space &space)
{
    KTRY(protect_region(space, __data_rel_ro_start, kernel_end, page_prot::KERNEL_DATA));
    KTRY(protect_region(space, __rodata_start, __rodata_end, page_prot::KERNEL_RODATA));
    KTRY(protect_region(space, __text_start, __text_end, page_prot::KERNEL_TEXT));

    const auto    image_first = align_down<vaddr_t>(symbol(__text_start), PAGE_4K);
    const auto    image_last = align_up<vaddr_t>(symbol(kernel_end), PAGE_4K);
    const vaddr_t window_last = KERNEL_BASE + kernel_window_size();

    if (image_first > KERNEL_BASE)
        KTRY(space.unmap_range(KERNEL_BASE, image_first - KERNEL_BASE, page_size::SIZE_4K));

    if (window_last > image_last)
        KTRY(space.unmap_range(image_last, window_last - image_last, page_size::SIZE_4K));

    const array<const char *, 4> guards{
        boot_stack_guard,
        boot_ist_double_fault_guard,
        boot_ist_nmi_guard,
        boot_ist_machine_check_guard,
    };

    for (const char *guard : guards)
        KTRY(space.unmap_range(symbol(guard), PAGE_4K, page_size::SIZE_4K));

    return Ok();
}

}  // namespace

Result<paddr_t, mm_error> kernel_env::alloc_table()
{
    return kernel::mm::pmm::alloc().map(zeroed);
}

void kernel_env::free_table(paddr_t phys)
{
    if (!in_image(phys))
        kernel::mm::pmm::free(page_size::SIZE_4K, phys);
}

paddr_t direct_map_end()
{
    return m_direct_end;
}

address_space &kernel_space()
{
    return m_kernel_space;
}

kernel::init::init_result component::init_kernel_space()
{
    namespace cpu = kernel::arch::x86_64::cpu;
    namespace memblock = kernel::mm::memblock;

    const boot_space space{image_phys(&m_pml4)};

    detect_paging_features();
    link_tables();

    fill_2m(
        m_kernel_pd,
        KERNEL_BASE,
        0,
        kernel_window_size(),
        page_prot::WRITE | page_prot::EXEC | page_prot::GLOBAL);

    memblock::remove(DIRECT_MAP_SIZE, ~paddr_t{0} - DIRECT_MAP_SIZE);

    const auto mapped = map_direct(space, kernel::boot::boot_info::current());

    if (mapped.is_err())
        return Err(init_error::NO_USABLE_MEMORY);

    enable_no_execute();
    cpu::write_cr3(space.root());
    m_direct_end = mapped.unwrap_ref();
    memblock::set_limit(m_direct_end);

    if (protect_image(space).is_err())
        return Err(init_error::NO_USABLE_MEMORY);

    tlb::flush_all_global();

    m_kernel_space = address_space{space.root()};

    return Ok();
}

kernel::init::init_result core_component::init_core()
{
    if (nx_supported() && !no_execute_active())
        return Err(init_error::HARDWARE_UNSUPPORTED);

    enable_core_paging_features();

    return Ok();
}

}  // namespace kernel::arch::x86_64::mmu
