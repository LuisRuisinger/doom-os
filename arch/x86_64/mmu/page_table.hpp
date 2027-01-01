#ifndef DOOM_OS_ARCH_X86_64_MMU_PAGE_TABLE_HPP_
#define DOOM_OS_ARCH_X86_64_MMU_PAGE_TABLE_HPP_

// =================================================================================================
// Standard library
// =================================================================================================

#include <algorithm>

// =================================================================================================
// Kernel files
// =================================================================================================

#include "kernel/core/result.hpp"
#include "kernel/core/types.hpp"
#include "kernel/debug/kpanic.hpp"
#include "kernel/sync/atomic.hpp"

// Keys one entry of a level covers.
#define PT_SPAN(P__, level__) (::kernel::core::u64{1} << (P__::BASE + (P__::BITS * (level__))))

// Entry of a table that covers a key.
#define PT_SLOT(table__, level__, key__) \
    policy.slots(table__)[((key__) / PT_SPAN(P, level__)) % (usize{1} << P::BITS)]

// Whoever sees a link stored by this also sees the table behind it.
#define PT_STORE(slot__, entry__)                                               \
    if consteval {                                                              \
        (slot__) = (entry__);                                                   \
    } else {                                                                    \
        sync::atomic_ref(slot__).store((entry__), sync::memory_order::RELEASE); \
    }

/**
 * @brief Walks and edits page tables, without knowing what a leaf means.
 *
 * A level is a number, 0 is the last one. An entry of 0 is empty. Everything else comes from a
 * policy P, so that page_table.cpp can run the same code on tiny tables at compile time:
 *
 *     LEVELS, BITS, BASE        levels, key bits per level, key bits below level 0
 *     kind_of(entry, level)     -> kind
 *     link(table)               -> entry, and target(entry) -> table
 *     split(entry, level, i)    -> entry i of the table that replaces a leaf
 *     slots(table)              -> u64 *
 *     alloc()                   -> Result<u64, error>, a table with any content
 *
 * Tables are never freed: cores also cache links to them, so that would take a shootdown of its
 * own. An edit that fails can leave an empty one behind, which later edits use.
 */
namespace kernel::arch::x86_64::mmu::page_table {

using kernel::core::Err;
using kernel::core::Ok;
using kernel::core::Result;
using kernel::core::u64;
using kernel::core::u8;
using kernel::core::usize;

enum class kind : u8 {
    EMPTY,
    TABLE,
    LEAF,
};

/**
 * @brief Entry a walk ended at, a leaf or empty.
 */
struct found {
    u64   entry;
    usize level;
};

/**
 * @brief Looks up the entry that decides a key.
 *
 * @param policy Policy of the tables.
 * @param table Root table.
 * @param key Key to look up.
 * @return The entry and its level.
 */
template <typename P>
[[nodiscard]] constexpr found find(const P &policy, u64 table, u64 key)
{
    for (usize level = P::LEVELS - 1;; --level) {
        const u64 entry = PT_SLOT(table, level, key);

        if (P::kind_of(entry, level) != kind::TABLE)
            return {.entry = entry, .level = level};

        table = P::target(entry);
    }
}

namespace detail {

/**
 * @brief The table behind a slot. A leaf or empty slot gets a new one that resolves to the same.
 */
template <typename P>
[[nodiscard]] constexpr Result<u64, typename P::error> table_behind(
    P &policy, u64 &slot, usize level)
{
    const u64 old = slot;

    if (P::kind_of(old, level) == kind::TABLE)
        return Ok(P::target(old));

    const auto table = policy.alloc();

    if (table.is_err())
        return table;

    for (usize i = 0; i < usize{1} << P::BITS; ++i)
        policy.slots(table.unwrap_ref())[i] = old == 0 ? 0 : P::split(old, level, i);

    PT_STORE(slot, P::link(table.unwrap_ref()))

    return table;
}

}  // namespace detail

/**
 * @brief Changes every entry in a range of keys. Splits leaves at its ends.
 *
 * @param policy Policy of the tables.
 * @param table Table to start in.
 * @param level Level of that table.
 * @param first First key.
 * @param last Key after the last one, in the same table. May not be 2^64.
 * @param op Called as op(key, level, u64 &entry) for each leaf or empty entry inside the range.
 *           Returns Ok(true) to store the entry, Ok(false) to go one level down, or an error.
 * @return The first error. Entries before the failed one stay changed.
 * @pre first and last are multiples of what an entry of level 0 covers.
 */
template <typename P, typename Op>
[[nodiscard]] constexpr Result<void, typename P::error> edit(
    P &policy, u64 table, usize level, u64 first, u64 last, Op &op)
{
    for (u64 stop = 0; first < last; first = stop) {
        stop = std::min(first | (PT_SPAN(P, level) - 1), last - 1) + 1;

        u64 &slot = PT_SLOT(table, level, first);

        if (P::kind_of(slot, level) != kind::TABLE && stop - first == PT_SPAN(P, level)) {
            u64                                   entry = slot;
            const Result<bool, typename P::error> stored = op(first, level, entry);

            if (stored.is_err())
                return Err(stored.unwrap_err_ref());

            if (stored.unwrap_ref()) {
                PT_STORE(slot, entry)
                continue;
            }
        }

        if (level == 0)
            KPANIC("page table: nothing below the entry for {:#X}", first);

        const auto below = detail::table_behind(policy, slot, level);

        if (below.is_err())
            return Err(below.unwrap_err_ref());

        const auto done = edit(policy, below.unwrap_ref(), level - 1, first, stop, op);

        if (done.is_err())
            return done;
    }

    return Ok();
}

#undef PT_SLOT
#undef PT_STORE

}  // namespace kernel::arch::x86_64::mmu::page_table

#endif  // DOOM_OS_ARCH_X86_64_MMU_PAGE_TABLE_HPP_
