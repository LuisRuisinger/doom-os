#ifndef DOOM_OS_KERNEL_CORE_UTILS_SHARED_PTR_HPP_
#define DOOM_OS_KERNEL_CORE_UTILS_SHARED_PTR_HPP_

// =================================================================================================
// Standard library
// =================================================================================================

#include <concepts>
#include <cstddef>
#include <memory>
#include <type_traits>
#include <utility>

// =================================================================================================
// Kernel files
// =================================================================================================

#include "kernel/core/result.hpp"
#include "kernel/core/types.hpp"
#include "kernel/core/utils/allocator.hpp"
#include "kernel/sync/atomic.hpp"

namespace kernel::core::utils {

template <typename T>
class shared_ptr;

template <typename T>
class weak_ptr;

namespace detail {

class control_block {
    using memory_order = kernel::sync::memory_order;

    kernel::sync::atomic<usize> m_strong{1};
    kernel::sync::atomic<usize> m_weak{1};
    void (*m_destroy_value)(control_block *);
    void (*m_free_block)(control_block *);

protected:
    control_block(void (*destroy_value)(control_block *), void (*free_block)(control_block *))
        : m_destroy_value(destroy_value),
          m_free_block(free_block)
    {
    }

public:
    [[nodiscard]] usize use_count() const
    {
        return m_strong.load(memory_order::RELAXED);
    }

    void acquire_strong()
    {
        m_strong.fetch_add(1, memory_order::RELAXED);
    }

    void acquire_weak()
    {
        m_weak.fetch_add(1, memory_order::RELAXED);
    }

    [[nodiscard]] bool try_acquire_strong()
    {
        usize count = m_strong.load(memory_order::RELAXED);

        while (count != 0) {
            if (m_strong.compare_exchange_weak(
                    count,
                    count + 1,
                    memory_order::ACQUIRE,
                    memory_order::RELAXED))
                return true;
        }

        return false;
    }

    void release_strong()
    {
        if (m_strong.fetch_sub(1, memory_order::ACQ_REL) != 1)
            return;

        m_destroy_value(this);
        release_weak();
    }

    void release_weak()
    {
        if (m_weak.fetch_sub(1, memory_order::ACQ_REL) == 1)
            m_free_block(this);
    }
};

template <typename T, typename Alloc>
class inplace_block final : public control_block {
    [[no_unique_address]] Alloc m_allocator;

    static void destroy_value(control_block *base)
    {
        std::destroy_at(&static_cast<inplace_block *>(base)->value);
    }

    static void free_block(control_block *base)
    {
        using allocator = std::allocator_traits<Alloc>::template rebind_alloc<inplace_block>;

        auto     *self = static_cast<inplace_block *>(base);
        allocator alloc(self->m_allocator);

        std::destroy_at(self);
        std::allocator_traits<allocator>::deallocate(alloc, self, 1);
    }

public:
    union {
        T value;
    };

    explicit inplace_block(const Alloc &alloc)
        : control_block(&destroy_value, &free_block),
          m_allocator(alloc)
    {
    }

    inplace_block(const inplace_block &) = delete;
    inplace_block &operator=(const inplace_block &) = delete;

    ~inplace_block()  // NOLINT(modernize-use-equals-default): = default is deleted by the union
    {
    }
};

struct shared_access {
    template <typename T>
    [[nodiscard]] static shared_ptr<T> adopt(control_block *block, T *ptr)
    {
        return shared_ptr<T>(block, ptr);
    }
};

}  // namespace detail

template <typename T>
class shared_ptr {
    static_assert(!std::is_array_v<T>, "shared_ptr does not support arrays");

    T                     *m_ptr = nullptr;
    detail::control_block *m_block = nullptr;

    shared_ptr(detail::control_block *block, T *ptr)
        : m_ptr(ptr),
          m_block(block)
    {
    }

    template <typename>
    friend class shared_ptr;
    template <typename>
    friend class weak_ptr;
    friend struct detail::shared_access;

public:
    using element_type = T;
    using weak_type = weak_ptr<T>;

    constexpr shared_ptr() = default;

    constexpr shared_ptr(std::nullptr_t /*unused*/)
    {
    }

    shared_ptr(const shared_ptr &other)
        : m_ptr(other.m_ptr),
          m_block(other.m_block)
    {
        if (m_block != nullptr)
            m_block->acquire_strong();
    }

    template <typename U>
        requires std::convertible_to<U *, T *>
    shared_ptr(const shared_ptr<U> &other)
        : m_ptr(other.m_ptr),
          m_block(other.m_block)
    {
        if (m_block != nullptr)
            m_block->acquire_strong();
    }

    shared_ptr(shared_ptr &&other) noexcept
        : m_ptr(std::exchange(other.m_ptr, nullptr)),
          m_block(std::exchange(other.m_block, nullptr))
    {
    }

    template <typename U>
        requires std::convertible_to<U *, T *>
    shared_ptr(shared_ptr<U> &&other) noexcept
        : m_ptr(std::exchange(other.m_ptr, nullptr)),
          m_block(std::exchange(other.m_block, nullptr))
    {
    }

    ~shared_ptr()
    {
        if (m_block != nullptr)
            m_block->release_strong();
    }

    shared_ptr &operator=(const shared_ptr &other)
    {
        shared_ptr(other).swap(*this);
        return *this;
    }

    shared_ptr &operator=(shared_ptr &&other) noexcept
    {
        shared_ptr(std::move(other)).swap(*this);
        return *this;
    }

    void reset()
    {
        shared_ptr().swap(*this);
    }

    void swap(shared_ptr &other) noexcept
    {
        std::swap(m_ptr, other.m_ptr);
        std::swap(m_block, other.m_block);
    }

    [[nodiscard]] T *get() const
    {
        return m_ptr;
    }

    [[nodiscard]] std::add_lvalue_reference_t<T> operator*() const
    {
        return *m_ptr;
    }

    [[nodiscard]] T *operator->() const
    {
        return m_ptr;
    }

    [[nodiscard]] usize use_count() const
    {
        return m_block != nullptr ? m_block->use_count() : 0;
    }

    explicit operator bool() const
    {
        return m_ptr != nullptr;
    }

    template <typename U>
    [[nodiscard]] bool operator==(const shared_ptr<U> &other) const
    {
        return m_ptr == other.m_ptr;
    }

    [[nodiscard]] bool operator==(std::nullptr_t /*unused*/) const
    {
        return m_ptr == nullptr;
    }
};

template <typename T>
class weak_ptr {
    T                     *m_ptr = nullptr;
    detail::control_block *m_block = nullptr;

public:
    using element_type = T;

    constexpr weak_ptr() = default;

    template <typename U>
        requires std::convertible_to<U *, T *>
    weak_ptr(const shared_ptr<U> &other)
        : m_ptr(other.m_ptr),
          m_block(other.m_block)
    {
        if (m_block != nullptr)
            m_block->acquire_weak();
    }

    weak_ptr(const weak_ptr &other)
        : m_ptr(other.m_ptr),
          m_block(other.m_block)
    {
        if (m_block != nullptr)
            m_block->acquire_weak();
    }

    weak_ptr(weak_ptr &&other) noexcept
        : m_ptr(std::exchange(other.m_ptr, nullptr)),
          m_block(std::exchange(other.m_block, nullptr))
    {
    }

    ~weak_ptr()
    {
        if (m_block != nullptr)
            m_block->release_weak();
    }

    weak_ptr &operator=(const weak_ptr &other)
    {
        weak_ptr(other).swap(*this);
        return *this;
    }

    weak_ptr &operator=(weak_ptr &&other) noexcept
    {
        weak_ptr(std::move(other)).swap(*this);
        return *this;
    }

    void reset()
    {
        weak_ptr().swap(*this);
    }

    void swap(weak_ptr &other) noexcept
    {
        std::swap(m_ptr, other.m_ptr);
        std::swap(m_block, other.m_block);
    }

    [[nodiscard]] usize use_count() const
    {
        return m_block != nullptr ? m_block->use_count() : 0;
    }

    [[nodiscard]] bool expired() const
    {
        return use_count() == 0;
    }

    [[nodiscard]] shared_ptr<T> lock() const
    {
        if (m_block == nullptr || !m_block->try_acquire_strong())
            return {};

        return detail::shared_access::adopt(m_block, m_ptr);
    }
};

template <typename T, typename Alloc, typename... Args>
[[nodiscard]] Result<shared_ptr<T>, alloc_error> allocate_shared(const Alloc &alloc, Args &&...args)
{
    using block = detail::inplace_block<T, Alloc>;
    using allocator = typename std::allocator_traits<Alloc>::template rebind_alloc<block>;

    allocator block_alloc(alloc);
    block    *self = std::allocator_traits<allocator>::allocate(block_alloc, 1);

    if (self == nullptr)
        return Err(alloc_error::OUT_OF_MEMORY);

    std::construct_at(self, alloc);
    std::construct_at(&self->value, std::forward<Args>(args)...);

    return Ok(detail::shared_access::adopt(self, &self->value));
}

}  // namespace kernel::core::utils

#endif  // DOOM_OS_KERNEL_CORE_UTILS_SHARED_PTR_HPP_
