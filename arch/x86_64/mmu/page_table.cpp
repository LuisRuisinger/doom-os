/**
 * @file
 * @brief Compile-time contracts of page_table.hpp. Passes by compiling.
 */

#include "arch/x86_64/mmu/page_table.hpp"

#include <utility>

#include "kernel/core/cast.hpp"
#include "kernel/core/utils/array.hpp"

namespace kernel::arch::x86_64::mmu::page_table {

namespace {

using kernel::core::utils::array;

constexpr u64 KEYS = 8;
constexpr u64 NOTHING = ~u64{0};

enum class failure : u8 {
    NO_MEMORY,
    OCCUPIED,
};

/**
 * @brief Tables of 2 entries on 3 levels, and next to them what every key must resolve to. An entry
 *        is its payload above two bits of kind.
 */
struct world {
    using error = failure;

    static constexpr usize LEVELS = 3;
    static constexpr usize BITS = 1;
    static constexpr usize BASE = 0;

    array<array<u64, 2>, 7> tables{};
    array<u64, KEYS>        expected{};
    usize                   live = 1;
    bool                    exhausted = false;

    static constexpr kind kind_of(u64 entry, usize /*level*/)
    {
        return (entry & 3) as(kind);
    }

    static constexpr u64 leaf(u64 value)
    {
        return (value << 2) | (kind::LEAF as(u64));
    }

    static constexpr u64 link(u64 table)
    {
        return (table << 2) | (kind::TABLE as(u64));
    }

    static constexpr u64 target(u64 entry)
    {
        return entry >> 2;
    }

    static constexpr u64 split(u64 entry, usize level, usize i)
    {
        return leaf((entry >> 2) + (i * PT_SPAN(world, level - 1)));
    }

    [[nodiscard]] constexpr u64 *slots(u64 table)
    {
        return tables[table].data();
    }

    [[nodiscard]] constexpr const u64 *slots(u64 table) const
    {
        return tables[table].data();
    }

    constexpr Result<u64, error> alloc()
    {
        if (exhausted)
            return Err(error::NO_MEMORY);

        tables[live].fill(NOTHING);  // any content

        return Ok<u64>(live++);
    }

    /**
     * @brief Maps [first, last) to the values from value up, or unmaps it for NOTHING. Mapping what
     *        is mapped fails.
     *
     * @return Whether the edit succeeded.
     */
    constexpr bool set(u64 first, u64 last, u64 value)
    {
        auto op = [=](u64 key, usize level, u64 &entry) -> Result<bool, error> {
            const u64 start = value + (key - first);

            if (value != NOTHING && entry != 0)
                return Err(error::OCCUPIED);

            entry = value == NOTHING ? 0 : leaf(start);

            return Ok(value == NOTHING || (level < 2 && start % PT_SPAN(world, level) == 0));
        };

        if (edit(*this, 0, LEVELS - 1, first, last, op).is_err())
            return false;

        for (u64 key = first; key < last; ++key)
            expected[key] = value == NOTHING ? NOTHING : value + (key - first);

        return true;
    }

    [[nodiscard]] constexpr bool agrees() const
    {
        for (u64 key = 0; key < KEYS; ++key) {
            const auto [entry, level] = find(*this, 0, key);
            const u64 value = (entry >> 2) + (key % PT_SPAN(world, level));

            if (expected[key] != (entry == 0 ? NOTHING : value))
                return false;
        }

        return true;
    }
};

/**
 * @brief Maps [First, Last), then unmaps every range and maps it again. After each edit every key
 *        must resolve as expected, a failed one must change nothing, and no slot may ever need a
 *        second table: 7 are all there are.
 */
template <u64 First, u64 Last, u64 Value>
constexpr bool edits_match = [] {
    for (u64 from = 0; from < KEYS && First < Last; ++from)
        for (u64 to = from + 1; to <= KEYS; ++to) {
            world w;

            w.expected.fill(NOTHING);

            const bool mapped = w.set(First, Last, Value) && w.agrees();
            const bool refused = !w.set(First, First + 1, 0) && w.agrees();

            w.exhausted = true;

            // Fails only if there is a leaf to split, and then must not change it.
            const bool intact = w.set(from, from + 1, NOTHING) || w.agrees();

            w.exhausted = false;

            if (!mapped || !refused || !intact)
                return false;

            const bool unmapped = w.set(from, to, NOTHING) && w.agrees();
            const bool emptied = w.set(0, KEYS, NOTHING) && w.agrees();
            const bool again = w.set(from, to, Value) && w.agrees();

            if (!unmapped || !emptied || !again)
                return false;
        }

    return true;
}();

static_assert([]<u64... I>(std::integer_sequence<u64, I...>) {
    return (edits_match<I / 2 % KEYS, (I / 2 / KEYS) + 1, I % 2> && ...);
}(std::make_integer_sequence<u64, KEYS * KEYS * 2>{}));

}  // namespace

}  // namespace kernel::arch::x86_64::mmu::page_table
