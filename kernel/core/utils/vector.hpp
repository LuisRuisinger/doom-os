#ifndef DOOM_OS_KERNEL_CORE_UTILS_VECTOR_HPP_
#define DOOM_OS_KERNEL_CORE_UTILS_VECTOR_HPP_

// =================================================================================================
// Standard library
// =================================================================================================

#include <algorithm>
#include <limits>
#include <memory>
#include <type_traits>
#include <utility>

// =================================================================================================
// Kernel files
// =================================================================================================

#include "kernel/core/result.hpp"
#include "kernel/core/types.hpp"
#include "kernel/core/utils/allocator.hpp"
#include "kernel/debug/kpanic.hpp"

namespace kernel::core::utils {

namespace detail {

template <typename T, bool Inline>
struct vector_buffer {
    T    *items = nullptr;
    usize capacity = 0;
};

template <typename T>
struct vector_buffer<T, true> {};

}  // namespace detail

template <typename T, typename Alloc>
class vector {
    [[no_unique_address]] Alloc                                           m_allocator;
    [[no_unique_address]] detail::vector_buffer<T, inline_storage<Alloc>> m_buffer;
    usize                                                                 m_size = 0;

    [[nodiscard]] static constexpr usize grown(usize capacity)
    {
        constexpr usize LIMIT = std::numeric_limits<usize>::max();

        if (capacity == 0)
            return 1;

        return capacity > LIMIT / 2 ? LIMIT : capacity * 2;
    }

    constexpr void copy_from(const vector &other)
    {
        for (usize i = 0; i < other.m_size; ++i)
            std::construct_at(data() + i, other.data()[i]);

        m_size = other.m_size;
    }

    constexpr void move_from(vector &other)
    {
        for (usize i = 0; i < other.m_size; ++i)
            std::construct_at(data() + i, std::move(other.data()[i]));

        m_size = other.m_size;
    }

    constexpr void release()
    {
        clear();

        if constexpr (!inline_storage<Alloc>) {
            if (m_buffer.items != nullptr)
                std::allocator_traits<Alloc>::deallocate(
                    m_allocator,
                    m_buffer.items,
                    m_buffer.capacity);

            m_buffer = {};
        }
    }

public:
    using value_type = T;
    using allocator_type = Alloc;
    using size_type = usize;
    using reference = T &;
    using const_reference = const T &;
    using pointer = T *;
    using const_pointer = const T *;
    using iterator = T *;
    using const_iterator = const T *;

    constexpr vector() = default;

    explicit constexpr vector(const Alloc &alloc)
        requires(!inline_storage<Alloc>)
        : m_allocator(alloc)
    {
    }

    vector(const vector &)
        requires inline_storage<Alloc> && std::is_trivially_copyable_v<T>
    = default;

    constexpr vector(const vector &other)
        requires inline_storage<Alloc>
    {
        copy_from(other);
    }

    vector(vector &&)
        requires inline_storage<Alloc> && std::is_trivially_copyable_v<T>
    = default;

    constexpr vector(vector &&other) noexcept
        requires inline_storage<Alloc>
    {
        move_from(other);
    }

    constexpr vector(vector &&other) noexcept
        requires(!inline_storage<Alloc>)
        : m_allocator(other.m_allocator),
          m_buffer(std::exchange(other.m_buffer, {})),
          m_size(std::exchange(other.m_size, 0))
    {
    }

    vector &operator=(const vector &)
        requires inline_storage<Alloc> && std::is_trivially_copyable_v<T>
    = default;

    constexpr vector &operator=(const vector &other)
        requires inline_storage<Alloc>
    {
        if (this != &other) {
            clear();
            copy_from(other);
        }

        return *this;
    }

    vector &operator=(vector &&)
        requires inline_storage<Alloc> && std::is_trivially_copyable_v<T>
    = default;

    constexpr vector &operator=(vector &&other) noexcept
        requires inline_storage<Alloc>
    {
        if (this != &other) {
            clear();
            move_from(other);
        }

        return *this;
    }

    constexpr vector &operator=(vector &&other) noexcept
        requires(!inline_storage<Alloc>)
    {
        if (this != &other) {
            release();
            m_allocator = other.m_allocator;
            m_buffer = std::exchange(other.m_buffer, {});
            m_size = std::exchange(other.m_size, 0);
        }

        return *this;
    }

    ~vector()
        requires inline_storage<Alloc> && std::is_trivially_destructible_v<T>
    = default;

    constexpr ~vector()
    {
        release();
    }

    [[nodiscard, gnu::always_inline]] constexpr usize capacity() const
    {
        if constexpr (inline_storage<Alloc>)
            return Alloc::CAPACITY;
        else
            return m_buffer.capacity;
    }

    [[nodiscard, gnu::always_inline]] constexpr usize size() const
    {
        return m_size;
    }

    [[nodiscard, gnu::always_inline]] constexpr bool empty() const
    {
        return m_size == 0;
    }

    [[nodiscard, gnu::always_inline]] constexpr T *data()
    {
        if constexpr (inline_storage<Alloc>)
            return m_allocator.data();
        else
            return m_buffer.items;
    }

    [[nodiscard, gnu::always_inline]] constexpr const T *data() const
    {
        if constexpr (inline_storage<Alloc>)
            return m_allocator.data();
        else
            return m_buffer.items;
    }

    [[nodiscard, gnu::always_inline]] constexpr T &operator[](usize index)
    {
        if (index >= m_size)
            KPANIC("vector: index out of range");

        return data()[index];
    }

    [[nodiscard, gnu::always_inline]] constexpr const T &operator[](usize index) const
    {
        if (index >= m_size)
            KPANIC("vector: index out of range");

        return data()[index];
    }

    [[nodiscard, gnu::always_inline]] constexpr T &front()
    {
        if (m_size == 0)
            KPANIC("vector: front on empty");

        return data()[0];
    }

    [[nodiscard, gnu::always_inline]] constexpr const T &front() const
    {
        if (m_size == 0)
            KPANIC("vector: front on empty");

        return data()[0];
    }

    [[nodiscard, gnu::always_inline]] constexpr T &back()
    {
        if (m_size == 0)
            KPANIC("vector: back on empty");

        return data()[m_size - 1];
    }

    [[nodiscard, gnu::always_inline]] constexpr const T &back() const
    {
        if (m_size == 0)
            KPANIC("vector: back on empty");

        return data()[m_size - 1];
    }

    [[nodiscard, gnu::always_inline]] constexpr T *begin()
    {
        return data();
    }

    [[nodiscard, gnu::always_inline]] constexpr const T *begin() const
    {
        return data();
    }

    [[nodiscard, gnu::always_inline]] constexpr T *end()
    {
        return data() + m_size;
    }

    [[nodiscard, gnu::always_inline]] constexpr const T *end() const
    {
        return data() + m_size;
    }

    [[nodiscard]] Result<void, alloc_error> reserve(usize count)
    {
        if (count <= capacity())
            return Ok();

        if constexpr (inline_storage<Alloc>) {
            return Err(alloc_error::OUT_OF_MEMORY);
        } else {
            T *items = std::allocator_traits<Alloc>::allocate(m_allocator, count);

            if (items == nullptr)
                return Err(alloc_error::OUT_OF_MEMORY);

            for (usize i = 0; i < m_size; ++i) {
                std::construct_at(items + i, std::move(m_buffer.items[i]));
                std::destroy_at(m_buffer.items + i);
            }

            if (m_buffer.items != nullptr)
                std::allocator_traits<Alloc>::deallocate(
                    m_allocator,
                    m_buffer.items,
                    m_buffer.capacity);

            m_buffer = {.items = items, .capacity = count};
            return Ok();
        }
    }

    template <typename... Args>
    [[nodiscard]] Result<T &, alloc_error> emplace_back(Args &&...args)
    {
        if (m_size == capacity())
            KTRY(reserve(grown(capacity())));

        T *slot = std::construct_at(data() + m_size, std::forward<Args>(args)...);

        ++m_size;
        return Ok(*slot);
    }

    [[nodiscard]] Result<T &, alloc_error> push_back(const T &value)
    {
        return emplace_back(value);
    }

    [[nodiscard]] Result<void, alloc_error> append(const T *items, usize count)
    {
        if (m_size + count > capacity())
            KTRY(reserve(std::max(m_size + count, grown(capacity()))));

        for (usize i = 0; i < count; ++i)
            std::construct_at(data() + m_size + i, items[i]);

        m_size += count;
        return Ok();
    }

    constexpr void pop_back()
    {
        if (m_size == 0)
            KPANIC("vector: pop_back on empty");

        std::destroy_at(data() + --m_size);
    }

    constexpr void clear()
    {
        for (usize i = 0; i < m_size; ++i)
            std::destroy_at(data() + i);

        m_size = 0;
    }
};

template <typename T, usize N>
using inplace_vector = vector<T, static_allocator<T, N>>;

}  // namespace kernel::core::utils

#endif  // DOOM_OS_KERNEL_CORE_UTILS_VECTOR_HPP_
