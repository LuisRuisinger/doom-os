#ifndef DOOM_OS_ARCH_X86_64_MMU_PAGING_HPP_
#define DOOM_OS_ARCH_X86_64_MMU_PAGING_HPP_

#include "arch/x86_64/mmu/page_table.hpp"
#include "kernel/core/cast.hpp"
#include "kernel/core/types.hpp"
#include "kernel/mm/page.hpp"

namespace kernel::arch::x86_64::mmu {

using kernel::core::paddr_t;
using kernel::core::u64;
using kernel::core::usize;
using kernel::core::vaddr_t;
using kernel::mm::bytes_in;
using kernel::mm::has;
using kernel::mm::page_prot;
using kernel::mm::page_size;
using kernel::mm::shift_of;

/**
 * @brief Optional paging features this CPU has. Set once, by init_kernel_space().
 */
struct features {
    bool no_execute;
    bool global_pages;
    bool gib_pages;
};

inline constinit features m_features{};

/**
 * @brief Entries of 4-level paging. Level 0 is the PT, level 3 the PML4.
 */
struct paging {
    static constexpr usize LEVELS = 4;
    static constexpr usize BITS = 9;
    static constexpr usize BASE = 12;
    static constexpr usize ENTRIES = usize{1} << BITS;

    static constexpr u64 PRESENT = u64{1} << 0;
    static constexpr u64 WRITABLE = u64{1} << 1;
    static constexpr u64 USER = u64{1} << 2;
    static constexpr u64 WRITE_THROUGH = u64{1} << 3;
    static constexpr u64 CACHE_DISABLE = u64{1} << 4;
    static constexpr u64 ACCESSED = u64{1} << 5;
    static constexpr u64 DIRTY = u64{1} << 6;
    static constexpr u64 LARGE = u64{1} << 7;
    static constexpr u64 GLOBAL = u64{1} << 8;
    static constexpr u64 HIDDEN = u64{1} << 9;  // ours: a leaf that only keeps its frame
    static constexpr u64 NO_EXECUTE = u64{1} << 63;
    static constexpr u64 ADDRESS_MASK = 0x000FFFFFFFFFF000;

    [[nodiscard]] static constexpr page_table::kind kind_of(u64 entry, usize level)
    {
        if (entry == 0)
            return page_table::kind::EMPTY;

        return level == 0 || (entry & (LARGE | HIDDEN)) != 0 ? page_table::kind::LEAF
                                                             : page_table::kind::TABLE;
    }

    [[nodiscard]] static constexpr paddr_t target(u64 entry)
    {
        return entry & ADDRESS_MASK;
    }

    [[nodiscard]] static constexpr u64 link(paddr_t table)
    {
        return table | PRESENT | WRITABLE | USER;
    }

    [[nodiscard]] static constexpr u64 split(u64 entry, usize level, usize i)
    {
        const u64 flags = entry & ~(ADDRESS_MASK | LARGE);

        return (target(entry) + (i * PT_SPAN(paging, level - 1))) | flags |
               (level == 1 ? 0 : LARGE);
    }

    [[nodiscard]] static u64 leaf(paddr_t frame, usize level, page_prot prot)
    {
        u64 entry = (frame & ADDRESS_MASK) | PRESENT;

        if (level != 0)
            entry |= LARGE;
        if (has(prot, page_prot::WRITE))
            entry |= WRITABLE;
        if (has(prot, page_prot::USER))
            entry |= USER;
        if (has(prot, page_prot::UNCACHED))
            entry |= CACHE_DISABLE | WRITE_THROUGH;
        if (has(prot, page_prot::GLOBAL) && m_features.global_pages)
            entry |= GLOBAL;
        if (!has(prot, page_prot::EXEC) && m_features.no_execute)
            entry |= NO_EXECUTE;

        return entry;
    }
};

static_assert(paging::target(paging::link(0x1000)) == 0x1000);
static_assert(paging::kind_of(paging::link(0x1000), 3) == page_table::kind::TABLE);
static_assert(paging::split(0x4000'0083, 2, 1) == 0x4020'0083);  // 1G into 2M
static_assert(paging::split(0x0020'0083, 1, 1) == 0x0020'1003);  // 2M into 4K

}  // namespace kernel::arch::x86_64::mmu

#endif  // DOOM_OS_ARCH_X86_64_MMU_PAGING_HPP_
