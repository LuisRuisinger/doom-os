#ifndef DOOM_OS_KERNEL_INIT_COMPONENT_HPP_
#define DOOM_OS_KERNEL_INIT_COMPONENT_HPP_

#include <type_traits>

#include "kernel/core/result.hpp"
#include "kernel/core/types.hpp"

namespace kernel::sync {

template <typename Owner>
class ranked_spinlock;

template <typename Owner>
class may_lock;

}  // namespace kernel::sync

namespace kernel::init {

using kernel::core::Result;
using kernel::core::u8;

template <typename... Ts>
struct type_list {};

using no_deps = type_list<>;

enum class init_error : u8 {
    UNSPECIFIED,
    DEPENDENCY_UNAVAILABLE,
    INVALID_BOOT_DATA,
    CAPACITY_EXCEEDED,
    NO_USABLE_MEMORY,
    HARDWARE_UNSUPPORTED,
};

using init_result = Result<void, init_error>;

struct no_context {};

inline no_context no_backing{};

struct no_resource {};

template <typename Component, typename Backing>
struct resource_binding;

template <typename Backing>
class resource_view {
    Backing &backing_m;

    template <typename, typename, typename...>
    friend struct component;

    template <typename Component>
    [[nodiscard]] auto &bind() const
    {
        return resource_binding<Component, Backing>::get(backing_m);
    }

public:
    explicit resource_view(Backing &backing)
        : backing_m(backing)
    {
    }
};

struct global {};
struct per_core {};

template <typename Component>
concept per_core_scope =
    requires { typename Component::scope; } && std::is_same_v<typename Component::scope, per_core>;

template <typename Component>
concept global_scope = !per_core_scope<Component>;

template <typename Component>
class global_slot {
    static inline constinit typename Component::resource value_m{};

    template <typename, typename>
    friend struct resource_binding;
    friend Component;
};

template <typename Component, typename Backing>
    requires global_scope<Component>
struct resource_binding<Component, Backing> {
    static typename Component::resource &get(Backing & /*unused*/)
    {
        return global_slot<Component>::value_m;
    }
};

template <typename Self, typename Resource, typename... Deps>
struct component {
private:
    component() = default;

public:
    using self = Self;
    using resource = Resource;
    using deps = type_list<Deps...>;

    // see kernel/sync/ranked_lock.hpp
    using lock = kernel::sync::ranked_spinlock<Self>;
    using permit = kernel::sync::may_lock<Self>;

protected:
    template <typename View>
    static Resource &own(View view)
    {
        static_assert(
            !std::is_same_v<Resource, no_resource>,
            "component owns no resource: declare one to use own()");

        return view.template bind<Self>();
    }

    template <typename Dep, typename View>
    static const auto &dep(View view)
    {
        static_assert(
            (std::is_same_v<Dep, Deps> || ...),
            "component declares no dependency on the component whose resource it "
            "is trying to read");
        static_assert(
            per_core_scope<Self> || !per_core_scope<Dep>,
            "a global component cannot read a per-core resource");

        return view.template bind<Dep>();
    }

    template <typename View>
    static auto &context(View view)
    {
        return view.backing_m;
    }
    friend Self;
};

}  // namespace kernel::init

#endif  // DOOM_OS_KERNEL_INIT_COMPONENT_HPP_
