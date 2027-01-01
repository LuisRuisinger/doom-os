/**
 * @file
 * @brief Compile-time contracts of range_tree.hpp. Passes by compiling.
 */

#include "kernel/mm/range_tree.hpp"

#include <utility>

#include "kernel/core/utils/array.hpp"

namespace kernel::mm::range_tree {

namespace {

using kernel::core::utils::array;

constexpr u64   LOW = 100;
constexpr usize SIZE = 32;
constexpr usize STEPS = 80;  // per run, clang allows few
constexpr usize MAX_GAP = 8;

/**
 * @brief Whether both sides of every range differ by at most one level, and all heights are right.
 */
constexpr bool balanced(const range *tree)
{
    if (tree == nullptr)
        return true;

    const u64 left = tree->child[0] == nullptr ? 0 : tree->child[0]->height;
    const u64 right = tree->child[1] == nullptr ? 0 : tree->child[1]->height;

    return std::max(left, right) - std::min(left, right) <= 1 &&
           tree->height == 1 + std::max(left, right) && balanced(tree->child[0]) &&
           balanced(tree->child[1]);
}

/**
 * @brief A tree over SIZE addresses, and next to it the range that should own each of them.
 */
struct world {
    array<range, SIZE>         ranges{};
    array<const range *, SIZE> owner{};
    range                     *tree = nullptr;

    [[nodiscard]] constexpr u64 first_gap(usize bytes) const
    {
        for (usize at = 0, free = 0; at < SIZE; ++at) {
            free = owner[at] == nullptr ? free + 1 : 0;

            if (free == bytes)
                return LOW + at + 1 - bytes;
        }

        return NO_GAP;
    }

    [[nodiscard]] constexpr bool agrees() const
    {
        for (usize at = 0; at < SIZE; ++at)
            if (find(tree, LOW + at) != owner[at] ||
                (at < MAX_GAP && find_gap(tree, LOW, LOW + SIZE, at + 1) != first_gap(at + 1)))
                return false;

        return balanced(tree);
    }

    /**
     * @brief Takes out the range at an address, or if there is none, adds one there.
     */
    constexpr void step(usize at, usize bytes)
    {
        const range *old = owner[at];

        if (old != nullptr) {
            tree = erase(tree, old->base);
            std::ranges::replace(owner, old, nullptr);
            return;
        }

        range &node = ranges[at];

        node = {.base = LOW + at, .end = LOW + at};

        for (; at < SIZE && owner[at] == nullptr && node.end - node.base < bytes; ++at, ++node.end)
            owner[at] = &node;

        tree = insert(tree, node);
    }
};

/**
 * @brief Adds and takes out ranges in a pseudo-random order, comparing every answer after each
 * step.
 */
template <u64 Seed>
constexpr bool answers_match = [] {
    world w;
    u64   random = Seed;

    for (usize i = 0; i < STEPS; ++i) {
        random = (random * 6364136223846793005) + 1442695040888963407;
        w.step((random >> 33) % SIZE, 1 + ((random >> 50) % 3));

        if (!w.agrees())
            return false;
    }

    return true;
}();

static_assert([]<u64... Seed>(std::integer_sequence<u64, Seed...>) {
    return (answers_match<Seed> && ...);
}(std::make_integer_sequence<u64, 12>{}));

}  // namespace

}  // namespace kernel::mm::range_tree
