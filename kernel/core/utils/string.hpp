#ifndef DOOM_OS_KERNEL_CORE_UTILS_STRING_HPP_
#define DOOM_OS_KERNEL_CORE_UTILS_STRING_HPP_

// =================================================================================================
// Standard library
// =================================================================================================

#include <algorithm>
#include <concepts>
#include <limits>

// =================================================================================================
// Kernel files
// =================================================================================================

#include "kernel/core/result.hpp"
#include "kernel/core/types.hpp"
#include "kernel/core/utils/allocator.hpp"
#include "kernel/core/utils/vector.hpp"

namespace kernel::core::utils {

// Keeps a '\0' after the last character whenever it is non-empty.
template <typename Alloc>
class string {
    static_assert(std::same_as<typename Alloc::value_type, char>, "a string allocates chars");

    vector<char, Alloc> m_chars;

    [[nodiscard]] static constexpr usize bounded_length(const char *text, usize count)
    {
        usize len = 0;
        while (len < count && text[len] != '\0')
            ++len;

        return len;
    }

    [[nodiscard]] Result<void, alloc_error> fit(usize length)
    {
        const usize needed = length + 1;
        if (length == 0 || needed <= m_chars.capacity())
            return Ok();

        return m_chars.reserve(std::max(needed, m_chars.capacity() * 2));
    }

    constexpr void terminate()
    {
        if (!m_chars.empty())
            m_chars.data()[m_chars.size()] = '\0';
    }

public:
    using value_type = char;
    using allocator_type = Alloc;
    using size_type = usize;
    using reference = char &;
    using const_reference = const char &;
    using pointer = char *;
    using const_pointer = const char *;
    using iterator = char *;
    using const_iterator = const char *;

    static constexpr usize NPOS = std::numeric_limits<usize>::max();

    constexpr string() = default;

    explicit constexpr string(const Alloc &alloc)
        requires(!inline_storage<Alloc>)
        : m_chars(alloc)
    {
    }

    [[nodiscard, gnu::always_inline]] constexpr usize capacity() const
    {
        const usize slots = m_chars.capacity();
        return slots == 0 ? 0 : slots - 1;
    }

    [[nodiscard, gnu::always_inline]] constexpr usize size() const
    {
        return m_chars.size();
    }

    [[nodiscard, gnu::always_inline]] constexpr usize length() const
    {
        return m_chars.size();
    }

    [[nodiscard, gnu::always_inline]] constexpr bool empty() const
    {
        return m_chars.empty();
    }

    [[nodiscard, gnu::always_inline]] constexpr char *data()
    {
        return m_chars.data();
    }

    [[nodiscard, gnu::always_inline]] constexpr const char *data() const
    {
        return m_chars.data();
    }

    [[nodiscard, gnu::always_inline]] constexpr const char *c_str() const
    {
        return m_chars.empty() ? "" : m_chars.data();
    }

    [[nodiscard, gnu::always_inline]] constexpr char &operator[](usize index)
    {
        return m_chars[index];
    }

    [[nodiscard, gnu::always_inline]] constexpr const char &operator[](usize index) const
    {
        return m_chars[index];
    }

    [[nodiscard, gnu::always_inline]] constexpr char &front()
    {
        return m_chars.front();
    }

    [[nodiscard, gnu::always_inline]] constexpr const char &front() const
    {
        return m_chars.front();
    }

    [[nodiscard, gnu::always_inline]] constexpr char &back()
    {
        return m_chars.back();
    }

    [[nodiscard, gnu::always_inline]] constexpr const char &back() const
    {
        return m_chars.back();
    }

    [[nodiscard, gnu::always_inline]] constexpr char *begin()
    {
        return m_chars.begin();
    }

    [[nodiscard, gnu::always_inline]] constexpr const char *begin() const
    {
        return m_chars.begin();
    }

    [[nodiscard, gnu::always_inline]] constexpr char *end()
    {
        return m_chars.end();
    }

    [[nodiscard, gnu::always_inline]] constexpr const char *end() const
    {
        return m_chars.end();
    }

    [[nodiscard]] Result<void, alloc_error> reserve(usize count)
    {
        return m_chars.reserve(count + 1);
    }

    constexpr void clear()
    {
        m_chars.clear();
    }

    // Copies at most count characters and stops early at a '\0'.
    [[nodiscard]] Result<void, alloc_error> append(const char *text, usize count)
    {
        const usize length = bounded_length(text, count);

        KTRY(fit(size() + length));
        KTRY(m_chars.append(text, length));

        terminate();
        return Ok();
    }

    [[nodiscard]] Result<void, alloc_error> append(const char *text)
    {
        return append(text, text == nullptr ? 0 : NPOS);
    }

    template <typename Other>
    [[nodiscard]] Result<void, alloc_error> append(const string<Other> &other)
    {
        return append(other.data(), other.size());
    }

    [[nodiscard]] Result<void, alloc_error> push_back(char c)
    {
        return append(&c, 1);
    }

    constexpr void pop_back()
    {
        m_chars.pop_back();
        terminate();
    }

    [[nodiscard]] Result<void, alloc_error> assign(const char *text, usize count)
    {
        const usize length = bounded_length(text, count);

        KTRY(fit(length));

        m_chars.clear();
        KTRY(m_chars.append(text, length));

        terminate();
        return Ok();
    }

    [[nodiscard]] Result<void, alloc_error> assign(const char *text)
    {
        return assign(text, text == nullptr ? 0 : NPOS);
    }

    template <typename Other>
    [[nodiscard]] Result<void, alloc_error> assign(const string<Other> &other)
    {
        return assign(other.data(), other.size());
    }

    [[nodiscard]] constexpr int compare(const char *text) const
    {
        const char *chars = data();
        usize       i = 0;

        for (; i < size() && text[i] != '\0'; ++i)
            if (chars[i] != text[i])
                return chars[i] < text[i] ? -1 : 1;

        if (i < size())
            return 1;

        return text[i] == '\0' ? 0 : -1;
    }

    template <typename Other>
    [[nodiscard, gnu::always_inline]] constexpr int compare(const string<Other> &other) const
    {
        return compare(other.c_str());
    }

    [[nodiscard, gnu::always_inline]] constexpr bool operator==(const char *text) const
    {
        return compare(text) == 0;
    }

    template <typename Other>
    [[nodiscard, gnu::always_inline]] constexpr bool operator==(const string<Other> &other) const
    {
        return size() == other.size() && compare(other) == 0;
    }

    [[nodiscard]] constexpr bool starts_with(const char *prefix) const
    {
        for (usize i = 0; prefix[i] != '\0'; ++i) {
            if (i >= size() || data()[i] != prefix[i])
                return false;
        }

        return true;
    }

    [[nodiscard]] constexpr bool ends_with(const char *suffix) const
    {
        usize count = 0;
        while (suffix[count] != '\0')
            ++count;

        if (count > size())
            return false;

        for (usize i = 0; i < count; ++i) {
            if (data()[size() - count + i] != suffix[i])
                return false;
        }

        return true;
    }

    [[nodiscard]] constexpr usize find(char c, usize from = 0) const
    {
        for (usize i = from; i < size(); ++i) {
            if (data()[i] == c)
                return i;
        }

        return NPOS;
    }
};

template <usize N>
using fixed_string = string<static_allocator<char, N + 1>>;

}  // namespace kernel::core::utils

#endif  // DOOM_OS_KERNEL_CORE_UTILS_STRING_HPP_
