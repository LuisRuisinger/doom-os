#ifndef DOOM_OS_ARCH_X86_64_MMU_ADDRESS_SPACE_HPP_
#define DOOM_OS_ARCH_X86_64_MMU_ADDRESS_SPACE_HPP_

// =================================================================================================
// Kernel files
// =================================================================================================

#include "arch/x86_64/mmu/mmu.hpp"
#include "arch/x86_64/mmu/page_table.hpp"
#include "arch/x86_64/mmu/paging.hpp"
#include "kernel/core/cast.hpp"
#include "kernel/core/result.hpp"
#include "kernel/core/types.hpp"
#include "kernel/mm/page.hpp"

namespace kernel::arch::x86_64::mmu {

#define NON_CANONICAL(va__) ((va__) >> 47 != 0 && (va__) >> 47 != 0x1FFFF)
#define SIZE_AT(level__)    ((paging::BASE + (paging::BITS * (level__))) as(page_size))

/**
 * @brief Maps, protects and unmaps ranges in one set of page tables. Does not own them.
 *
 * Operations on the same tables must not run at the same time. None of them flushes a TLB: after
 * protect() and hide(), that is up to the caller. Ranges must consist of whole 4K pages, otherwise
 * INVALID_ADDRESS is returned.
 *
 * @tparam Source Memory for the tables: alloc_table() -> Result<paddr_t, mm_error>, with any
 *                content. It is never given back.
 */
template <typename Source>
class address_space {
    using status = kernel::core::Result<void, mm_error>;

    paddr_t m_root;
    Source  m_source;

    struct tables : paging {
        using error = mm_error;

        const Source &source;

        explicit tables(const Source &from)
            : source(from)
        {
        }

        [[nodiscard]] static u64 *slots(paddr_t table)
        {
            return (DIRECT_MAP_BASE + table) as(u64 *);
        }

        [[nodiscard]] Result<paddr_t, mm_error> alloc() const
        {
            return source.alloc_table();
        }
    };

    template <typename Op>
    [[nodiscard]] status edit(vaddr_t va, u64 length, Op op) const
    {
        const vaddr_t last = va + length;

        if (((va | length) & (kernel::mm::FRAME_SIZE - 1)) != 0 || last <= va ||
            NON_CANONICAL(va) || va >> 47 != (last - 1) >> 47)
            return kernel::core::Err(mm_error::INVALID_ADDRESS);

        tables in{m_source};

        return page_table::edit(in, m_root, paging::LEVELS - 1, va, last, op);
    }

public:
    /**
     * @brief Refers to page tables.
     *
     * @param root Physical address of the PML4.
     * @param source Memory for the tables below it.
     */
    explicit address_space(paddr_t root, Source source = {})
        : m_root(root),
          m_source(source)
    {
    }

    /**
     * @brief Maps a range. Mapping it again the same way succeeds and changes nothing.
     *
     * @param va First address.
     * @param pa Physical address it maps to.
     * @param length Bytes.
     * @param size Largest page to use. Smaller ones are used where alignment requires it.
     * @param prot Protection.
     * @return CONFLICT if a page is mapped differently, or the error of the source. The pages
     * before it stay mapped.
     */
    [[nodiscard]] status map(
        vaddr_t va, paddr_t pa, u64 length, page_size size, page_prot prot) const
    {
        if ((pa & (kernel::mm::FRAME_SIZE - 1)) != 0)
            return kernel::core::Err(mm_error::INVALID_ADDRESS);

        if (size == page_size::SIZE_1G && !m_features.gib_pages)
            size = page_size::SIZE_2M;

        const auto op = [=](u64 key, usize level, u64 &entry) -> Result<bool, mm_error> {
            const u64  span = PT_SPAN(paging, level);
            const u64  old = entry;
            const bool fits = span <= bytes_in(size) && (pa + (key - va)) % span == 0;

            entry = paging::leaf(pa + (key - va), level, prot);

            if (old != 0 && ((old ^ entry) & ~(paging::ACCESSED | paging::DIRTY)) != 0)
                return kernel::core::Err(mm_error::CONFLICT);

            return kernel::core::Ok(fits || old != 0);
        };

        return edit(va, length, op);
    }

    /**
     * @brief Changes the protection of a mapped range.
     *
     * @param va First address.
     * @param length Bytes.
     * @param prot New protection.
     * @return NOT_MAPPED at the first hole, or the error of the source. The pages before it stay
     *         changed.
     */
    [[nodiscard]] status protect(vaddr_t va, u64 length, page_prot prot) const
    {
        const auto op = [=](u64, usize level, u64 &entry) -> Result<bool, mm_error> {
            if ((entry & paging::PRESENT) == 0)
                return kernel::core::Err(mm_error::NOT_MAPPED);

            entry = paging::leaf(paging::target(entry), level, prot);

            return kernel::core::Ok(true);
        };

        return edit(va, length, op);
    }

    /**
     * @brief Unmaps a range, but keeps its frames in the entries: until every core has flushed its
     *        TLB, they can still be reached.
     *
     * @param va First address.
     * @param length Bytes.
     * @return NOT_MAPPED at the first hole, or the error of the source. The pages before it are
     *         hidden.
     */
    [[nodiscard]] status hide(vaddr_t va, u64 length) const
    {
        return edit(va, length, [](u64, usize, u64 &entry) -> Result<bool, mm_error> {
            if ((entry & paging::PRESENT) == 0)
                return kernel::core::Err(mm_error::NOT_MAPPED);

            entry = (entry & ~paging::PRESENT) | paging::HIDDEN;

            return kernel::core::Ok(true);
        });
    }

    /**
     * @brief Empties a hidden range, once no TLB leads to its frames anymore.
     *
     * @param va First address.
     * @param length Bytes.
     * @param release Called as release(paddr_t, page_size) for each page.
     * @return NOT_MAPPED at the first page that is not hidden.
     */
    template <typename Release>
    [[nodiscard]] status clear(vaddr_t va, u64 length, Release release) const
    {
        return edit(va, length, [&](u64, usize level, u64 &entry) -> Result<bool, mm_error> {
            if ((entry & (paging::PRESENT | paging::HIDDEN)) != paging::HIDDEN)
                return kernel::core::Err(mm_error::NOT_MAPPED);

            release(paging::target(entry), SIZE_AT(level));
            entry = 0;

            return kernel::core::Ok(true);
        });
    }

    /**
     * @brief Looks up where an address leads.
     *
     * @param va Address.
     * @return The page and the offset into it, or NOT_MAPPED.
     */
    [[nodiscard]] Result<kernel::mm::mapping, mm_error> translate(vaddr_t va) const
    {
        if (NON_CANONICAL(va))
            return kernel::core::Err(mm_error::INVALID_ADDRESS);

        const auto [entry, level] = page_table::find(tables{m_source}, m_root, va);

        if ((entry & paging::PRESENT) == 0)
            return kernel::core::Err(mm_error::NOT_MAPPED);

        page_prot prot{};

        if ((entry & paging::WRITABLE) != 0)
            prot |= page_prot::WRITE;
        if ((entry & paging::NO_EXECUTE) == 0)
            prot |= page_prot::EXEC;
        if ((entry & paging::USER) != 0)
            prot |= page_prot::USER;
        if ((entry & paging::GLOBAL) != 0)
            prot |= page_prot::GLOBAL;
        if ((entry & paging::CACHE_DISABLE) != 0)
            prot |= page_prot::UNCACHED;

        return kernel::core::Ok<kernel::mm::mapping>(
            paging::target(entry),
            va & (PT_SPAN(paging, level) - 1),
            SIZE_AT(level),
            prot);
    }
};

#undef NON_CANONICAL
#undef SIZE_AT

}  // namespace kernel::arch::x86_64::mmu

#endif  // DOOM_OS_ARCH_X86_64_MMU_ADDRESS_SPACE_HPP_
