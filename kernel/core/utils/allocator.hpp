#ifndef DOOM_OS_KERNEL_CORE_UTILS_ALLOCATOR_HPP_
#define DOOM_OS_KERNEL_CORE_UTILS_ALLOCATOR_HPP_

// =================================================================================================
// Standard library
// =================================================================================================

#include <type_traits>

// =================================================================================================
// Kernel files
// =================================================================================================

#include "kernel/core/types.hpp"

namespace kernel::core::utils {

enum class alloc_error : u8 {
    OUT_OF_MEMORY,
};

template <typename Alloc>
concept inline_storage = Alloc::INLINE_STORAGE;

template <typename T, usize N>
class static_allocator {
    static_assert(N > 0, "a static_allocator cannot have zero capacity");

    struct none {};

    union {
        none m_none{};
        T    m_items[N];
    };

public:
    using value_type = T;

    static constexpr bool  INLINE_STORAGE = true;
    static constexpr usize CAPACITY = N;

    constexpr static_allocator()  // NOLINT(modernize-use-equals-default): deleted by the union
    {
    }

    static_allocator(const static_allocator &)
        requires std::is_trivially_copyable_v<T>
    = default;

    constexpr static_allocator(const static_allocator & /*unused*/)
    {
    }

    static_allocator &operator=(const static_allocator &)
        requires std::is_trivially_copyable_v<T>
    = default;

    constexpr static_allocator &operator=(const static_allocator & /*unused*/)
    {
        return *this;
    }

    ~static_allocator()
        requires std::is_trivially_destructible_v<T>
    = default;

    constexpr ~static_allocator()  // NOLINT(modernize-use-equals-default): deleted by the union
    {
    }

    [[nodiscard, gnu::always_inline]] constexpr T *data()
    {
        return m_items;
    }

    [[nodiscard, gnu::always_inline]] constexpr const T *data() const
    {
        return m_items;
    }
};

}  // namespace kernel::core::utils

#endif  // DOOM_OS_KERNEL_CORE_UTILS_ALLOCATOR_HPP_
