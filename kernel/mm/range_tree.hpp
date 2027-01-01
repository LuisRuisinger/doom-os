#ifndef DOOM_OS_KERNEL_MM_RANGE_TREE_HPP_
#define DOOM_OS_KERNEL_MM_RANGE_TREE_HPP_

// =================================================================================================
// Standard library
// =================================================================================================

#include <algorithm>

// =================================================================================================
// Kernel files
// =================================================================================================

#include "kernel/core/types.hpp"

/**
 * @brief Address ranges in an AVL tree, sorted by address. Finds the range at an address and the
 *        first gap of a size, each in one way down the tree.
 *
 * A tree is a pointer to its root, nullptr is an empty one. The caller owns the ranges, the tree
 * only links them and never allocates.
 */
namespace kernel::mm::range_tree {

using kernel::core::u64;
using kernel::core::usize;

/**
 * @brief Used addresses [base, end). The rest belongs to the tree and describes the subtree of this
 *        range: the addresses it spans and the largest gap between any two ranges in it.
 */
struct range {
    u64    base;
    u64    end;
    range *child[2]{};
    u64    first{};
    u64    last{};
    u64    gap{};
    u64    height{};
};

static_assert(sizeof(range) == 64);

inline constexpr u64 NO_GAP = ~u64{0};

#define HEIGHT(tree__) ((tree__) == nullptr ? 0 : (tree__)->height)

// Largest gap in [low, high), which must contain the whole tree.
#define LARGEST_GAP(tree__, low__, high__) \
    ((tree__) == nullptr                   \
         ? (high__) - (low__)              \
         : std::max({(tree__)->first - (low__), (tree__)->gap, (high__) - (tree__)->last}))

namespace detail {

/**
 * @brief Recomputes what a range says about its subtree, from its children.
 */
constexpr void update(range &node)
{
    const auto [left, right] = node.child;

    node.first = left == nullptr ? node.base : left->first;
    node.last = right == nullptr ? node.end : right->last;
    node.gap =
        std::max(LARGEST_GAP(left, node.first, node.base), LARGEST_GAP(right, node.end, node.last));
    node.height = 1 + std::max(HEIGHT(left), HEIGHT(right));
}

/**
 * @brief Moves the child on one side above its parent.
 *
 * @return The child, now the root of the two.
 */
constexpr range *rotate(range &parent, usize side)
{
    range &child = *parent.child[side];

    parent.child[side] = child.child[1 - side];
    child.child[1 - side] = &parent;
    update(parent);
    update(child);

    return &child;
}

/**
 * @brief Updates a range after a change below it, and rotates if one side is two levels higher.
 *
 * @return The root of the subtree.
 */
constexpr range *balance(range &node)
{
    const usize high = HEIGHT(node.child[1]) > HEIGHT(node.child[0]) ? 1 : 0;
    const usize low = 1 - high;

    update(node);

    if (HEIGHT(node.child[high]) <= HEIGHT(node.child[low]) + 1)
        return &node;

    range &child = *node.child[high];

    if (HEIGHT(child.child[low]) > HEIGHT(child.child[high]))
        node.child[high] = rotate(child, low);

    return rotate(node, high);
}

}  // namespace detail

/**
 * @brief Looks up the range that contains an address.
 *
 * @return The range, or nullptr.
 */
[[nodiscard]] constexpr range *find(range *tree, u64 address)
{
    while (tree != nullptr && (address < tree->base || address >= tree->end))
        tree = tree->child[address < tree->base ? 0 : 1];

    return tree;
}

/**
 * @brief Looks for the lowest gap of a size.
 *
 * @param tree Tree to search.
 * @param low Lowest address allowed.
 * @param high End of the addresses allowed. All ranges lie in [low, high).
 * @param bytes Size needed.
 * @return Start of the gap, or NO_GAP.
 */
[[nodiscard]] constexpr u64 find_gap(const range *tree, u64 low, u64 high, u64 bytes)
{
    while (tree != nullptr) {
        if (LARGEST_GAP(tree->child[0], low, tree->base) >= bytes) {
            high = tree->base;
            tree = tree->child[0];
        } else {
            low = tree->end;
            tree = tree->child[1];
        }
    }

    return high - low >= bytes ? low : NO_GAP;
}

/**
 * @brief Adds a range.
 *
 * @param tree Tree to change.
 * @param node Range to link in. Only base and end need to be set.
 * @return The new root.
 * @pre It overlaps no other range.
 */
[[nodiscard]] constexpr range *insert(range *tree, range &node)
{
    if (tree == nullptr) {
        node = {.base = node.base, .end = node.end};
        detail::update(node);

        return &node;
    }

    range *&next = tree->child[node.base < tree->base ? 0 : 1];

    next = insert(next, node);

    return detail::balance(*tree);
}

/**
 * @brief Takes a range out.
 *
 * @param tree Tree to change.
 * @param base Start of the range.
 * @return The new root.
 * @pre The range is in the tree.
 */
[[nodiscard]] constexpr range *erase(range *tree, u64 base)
{
    const auto [left, right] = tree->child;

    if (base != tree->base) {
        range *&next = tree->child[base < tree->base ? 0 : 1];

        next = erase(next, base);
    } else if (left == nullptr || right == nullptr) {
        return left == nullptr ? right : left;
    } else {
        // the next higher range takes its place
        tree = find(right, right->first);
        range *const rest = erase(right, tree->base);

        tree->child[0] = left;
        tree->child[1] = rest;
    }

    return detail::balance(*tree);
}

#undef HEIGHT
#undef LARGEST_GAP

}  // namespace kernel::mm::range_tree

#endif  // DOOM_OS_KERNEL_MM_RANGE_TREE_HPP_
