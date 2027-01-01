#include "kernel/mm/vmm.hpp"

#include "arch/x86_64/mmu/address_space.hpp"
#include "arch/x86_64/mmu/tlb.hpp"
#include "kernel/core/cast.hpp"
#include "kernel/core/utils/bits.hpp"
#include "kernel/debug/kpanic.hpp"
#include "kernel/mm/pmm.hpp"
#include "kernel/mm/range_tree.hpp"
#include "kernel/sync/atomic.hpp"
#include "kernel/sync/ranked_lock.hpp"

namespace kernel::mm::vmm {

namespace {

namespace mmu = kernel::arch::x86_64::mmu;

using kernel::core::Err;
using kernel::core::Ok;
using kernel::core::u64;
using kernel::core::utils::align_down;
using kernel::core::utils::align_up;
using range_tree::range;

using kernel::sync::atomic_ref;
using kernel::sync::irq_guard;
using kernel::sync::memory_order;

using lock_guard = kernel::sync::guard<component>;

// The range includes the unmapped guard page after the allocation.
struct allocation : range {
    allocation *next;  // in m_pending or m_unused
};

constinit component::lock m_lock{};

range      *m_allocations = nullptr;
allocation *m_unused = nullptr;

// Freed, but other cores may still reach the pages, so they stay in m_allocations as well. Taken
// without the lock, so only accessed through atomic_ref.
allocation *m_pending = nullptr;

class pmm_tables {
    pmm::permit m_ctx;

public:
    explicit pmm_tables(pmm::permit ctx)
        : m_ctx(ctx)
    {
    }

    [[nodiscard]] Result<paddr_t, mm_error> alloc_table() const
    {
        return pmm::alloc(m_ctx);
    }
};

using address_space = mmu::address_space<pmm_tables>;

// Must not outlive the guard.
[[nodiscard]] address_space kernel_space(const lock_guard &guard)
{
    return address_space{mmu::kernel_root(), pmm_tables{guard}};
}

// Maps fresh frames from end up to last. end moves along, also if that fails halfway.
[[nodiscard]] Result<void, mm_error> back(
    const lock_guard &guard, vaddr_t &end, vaddr_t last, page_prot prot)
{
    for (; end < last; end += FRAME_SIZE) {
        const paddr_t frame = KTRY(pmm::alloc(guard));
        const auto    mapped =
            kernel_space(guard).map(end, frame, FRAME_SIZE, page_size::SIZE_4K, prot);

        if (mapped.is_err()) {
            pmm::free(guard, page_size::SIZE_4K, frame);
            return mapped;
        }
    }

    return Ok();
}

// Fails on an allocation that is already hidden.
[[nodiscard]] Result<void, mm_error> hide(const lock_guard &guard, allocation &entry)
{
    KTRY(kernel_space(guard).hide(entry.base, entry.end - FRAME_SIZE - entry.base));

    const atomic_ref pending(m_pending);

    entry.next = pending.load(memory_order::RELAXED);
    while (!pending.compare_exchange_weak(entry.next, &entry)) {
    }

    return Ok();
}

}  // namespace

Result<void *, mm_error> alloc(permit ctx, usize bytes, page_prot prot)
{
    if (bytes == 0 || bytes > mmu::VMALLOC_SIZE)
        return Err(mm_error::INVALID_ADDRESS);

    const u64 size = align_up<u64>(bytes, FRAME_SIZE);

    lock_guard const guard(ctx, m_lock);

    if (m_unused == nullptr) {
        auto *fresh = phy_to_vrt(KTRY(pmm::alloc(guard))) as(allocation *);

        for (usize i = 0; i < FRAME_SIZE / sizeof(allocation); ++i) {
            fresh[i].next = m_unused;
            m_unused = &fresh[i];
        }
    }

    const vaddr_t base = range_tree::find_gap(
        m_allocations,
        mmu::VMALLOC_BASE,
        mmu::VMALLOC_BASE + mmu::VMALLOC_SIZE,
        size + FRAME_SIZE);

    if (base == range_tree::NO_GAP)
        return Err(mm_error::OUT_OF_MEMORY);

    vaddr_t    end = base;
    const auto backed = back(guard, end, base + size, prot);

    if (end == base)
        return Err(backed.unwrap_err_ref());

    allocation &entry = *m_unused;

    m_unused = entry.next;
    entry = {
        {.base = base, .end = end + FRAME_SIZE},
        nullptr
    };
    m_allocations = range_tree::insert(m_allocations, entry);

    if (backed.is_err()) {
        KTRY(hide(guard, entry));
        return Err(backed.unwrap_err_ref());
    }

    return Ok(base as(void *));
}

Result<void, mm_error> free(permit ctx, void *ptr, usize bytes)
{
    const vaddr_t base = ptr as(vaddr_t);

    lock_guard const guard(ctx, m_lock);

    range *entry = range_tree::find(m_allocations, base);

    if (entry == nullptr || entry->base != base ||
        entry->end != base + align_up<u64>(bytes, FRAME_SIZE) + FRAME_SIZE)
        return Err(mm_error::INVALID_ADDRESS);

    return hide(guard, static_cast<allocation &>(*entry));
}

void reclaim()
{
    const atomic_ref pending(m_pending);

    // Most calls find nothing, and a plain read leaves the cache line with the other cores.
    if (pending.load(memory_order::RELAXED) == nullptr)
        return;

    allocation *freed = pending.exchange(nullptr);

    mmu::tlb::shootdown();

    while (freed != nullptr) {
        allocation &entry = *freed;

        const irq_guard  irq;
        const lock_guard guard(irq, m_lock);

        const auto cleared = kernel_space(guard).clear(
            entry.base,
            entry.end - FRAME_SIZE - entry.base,
            [&](paddr_t frame, page_size size) { pmm::free(guard, size, frame); });

        if (cleared.is_err())
            KPANIC("vmm: allocation at {:#018X} is not fully hidden", entry.base);

        m_allocations = range_tree::erase(m_allocations, entry.base);

        freed = entry.next;
        entry.next = m_unused;
        m_unused = &entry;
    }
}

Result<void, mm_error> protect(void *ptr, usize bytes, page_prot prot)
{
    const vaddr_t first = ptr as(vaddr_t);
    const auto                last = align_up<vaddr_t>(first + bytes, FRAME_SIZE);

    if (bytes == 0 || (first & (FRAME_SIZE - 1)) != 0 || last <= first)
        return Err(mm_error::INVALID_ADDRESS);

    Result<void, mm_error> done = Err(mm_error::INVALID_ADDRESS);

    {
        const irq_guard  irq;
        const lock_guard guard(irq, m_lock);

        const range *entry = range_tree::find(m_allocations, first);

        if (entry != nullptr && last <= entry->end - FRAME_SIZE)
            done = kernel_space(guard).protect(first, last - first, prot);
    }

    mmu::tlb::shootdown();

    return done;
}

Result<mapping, mm_error> vrt_to_phy(permit ctx, vaddr_t va)
{
    lock_guard const guard(ctx, m_lock);

    return kernel_space(guard).translate(va);
}

Result<volatile void *, mm_error> map_mmio(permit ctx, paddr_t pa, usize bytes)
{
    if (bytes == 0 || pa >= mmu::MMIO_MAP_SIZE || bytes > mmu::MMIO_MAP_SIZE - pa)
        return Err(mm_error::INVALID_ADDRESS);

    const auto first = align_down<paddr_t>(pa, FRAME_SIZE);
    const auto last = align_up<paddr_t>(pa + bytes, FRAME_SIZE);

    {
        lock_guard const guard(ctx, m_lock);

        KTRY(kernel_space(guard).map(
            mmu::MMIO_MAP_BASE + first,
            first,
            last - first,
            page_size::SIZE_4K,
            page_prot::MMIO));
    }

    return Ok((mmu::MMIO_MAP_BASE + pa) as(volatile void *));
}

}  // namespace kernel::mm::vmm
