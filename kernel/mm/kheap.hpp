#ifndef DOOM_OS_KERNEL_MM_KHEAP_HPP_
#define DOOM_OS_KERNEL_MM_KHEAP_HPP_

#include <cstddef>
#include <limits>

#include "kernel/core/types.hpp"
#include "kernel/init/component.hpp"
#include "kernel/mm/vmm.hpp"

namespace kernel::mm::kheap {

using kernel::core::usize;

[[nodiscard]] void *alloc(usize bytes, usize alignment = 2 * sizeof(void *));
void free(void *ptr);

struct component;

template <typename T>
class allocator;

class heap_access {
    [[nodiscard]] static void *allocate(usize bytes, usize alignment);
    static void deallocate(void *ptr);

    template <typename>
    friend class allocator;
};

template <typename T>
class allocator {
    constexpr allocator() = default;

    template <typename>
    friend class allocator;
    friend struct component;

public:
    using value_type = T;

    template <typename U>
    constexpr allocator(const allocator<U> & /*unused*/) noexcept
    {
    }

    [[nodiscard]] T *allocate(usize n) const
    {
        if (n > std::numeric_limits<usize>::max() / sizeof(T))
            return nullptr;

        return static_cast<T *>(heap_access::allocate(n * sizeof(T), alignof(T)));
    }

    void deallocate(T *ptr, usize /*unused*/) const
    {
        heap_access::deallocate(ptr);
    }

    template <typename U>
    constexpr bool operator==(const allocator<U> & /*unused*/) const noexcept
    {
        return true;
    }
};

struct component
    : kernel::init::component<component, allocator<std::byte>, kernel::mm::vmm::component> {
    static constexpr auto *name = "KHEAP";

    static kernel::init::init_result init_heap();

    template <typename View>
    static kernel::init::init_result init(View /*unused*/)
    {
        return init_heap();
    }

private:
    static allocator<std::byte> &root();

    friend struct kernel::init::resource_binding<component, kernel::init::no_context>;
};

}  // namespace kernel::mm::kheap

template <>
struct kernel::init::resource_binding<kernel::mm::kheap::component, kernel::init::no_context> {
    static kernel::mm::kheap::allocator<std::byte> &get(no_context & /*unused*/)
    {
        return kernel::mm::kheap::component::root();
    }
};

#endif  // DOOM_OS_KERNEL_MM_KHEAP_HPP_
