#ifndef DOOM_OS_KERNEL_MM_KHEAP_HPP_
#define DOOM_OS_KERNEL_MM_KHEAP_HPP_

#include <cstddef>
#include <limits>

#include "kernel/core/types.hpp"
#include "kernel/init/component.hpp"
#include "kernel/mm/vmm.hpp"
#include "kernel/sync/ranked_lock.hpp"

namespace kernel::mm::kheap {

using kernel::core::usize;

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
    friend class kernel::init::global_slot<component>;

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
    using scope = kernel::init::global;
    static constexpr auto *name = "KHEAP";

    static kernel::init::init_result init_heap();

    template <typename View>
    static kernel::init::init_result init(View /*unused*/)
    {
        return init_heap();
    }
};

using permit = component::permit;

[[nodiscard]] void *alloc(permit ctx, usize bytes, usize alignment = 2 * sizeof(void *));
void free(permit ctx, void *ptr);

// For callers that hold no lock and cannot pass a proof, such as operator new.
[[nodiscard]] void *alloc(usize bytes, usize alignment = 2 * sizeof(void *));
void free(void *ptr);

}  // namespace kernel::mm::kheap

#endif  // DOOM_OS_KERNEL_MM_KHEAP_HPP_
