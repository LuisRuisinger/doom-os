#ifndef DOOM_OS_KERNEL_INIT_INIT_HPP_
#define DOOM_OS_KERNEL_INIT_INIT_HPP_

#include "arch/x86_64/cpu/cpu.hpp"
#include "kernel/core/reflect.hpp"
#include "kernel/core/types.hpp"
#include "kernel/debug/console.hpp"
#include "kernel/debug/kprint.hpp"
#include "kernel/init/component.hpp"
#include "kernel/init/init_graph.hpp"

namespace kernel::init {

using kernel::core::u32;
using kernel::core::usize;

inline constexpr usize INIT_LOG_WIDTH = 80;

template <typename Component>
concept logs_during_init = requires { requires Component::logs; };

class default_init_logger {
    usize column_m{};

    [[nodiscard]] static constexpr usize digits(u32 value)
    {
        usize count = 1;

        for (; value >= 10; value /= 10)
            ++count;

        return count;
    }

    void align(usize status_length)
    {
        if (column_m + 3 + status_length > INIT_LOG_WIDTH) {
            KPRINTLN("");
            column_m = 0;
        }

        kernel::debug::console_write(" ", 1);

        for (usize column = column_m + 2 + status_length; column < INIT_LOG_WIDTH; ++column)
            kernel::debug::console_write(".", 1);

        kernel::debug::console_write(" ", 1);
    }

    template <typename Component, typename Backing>
    void prefix(Backing &backing)
    {
        constexpr usize name_length = __builtin_strlen(Component::name);

        if constexpr (requires { backing.logical_id; }) {
            KPRINT("[init][core {}] {}", backing.logical_id, Component::name);
            column_m = sizeof("[init][core ] ") - 1 + digits(backing.logical_id) + name_length;
        } else {
            KPRINT("[init] {}", Component::name);
            column_m = sizeof("[init] ") - 1 + name_length;
        }
    }

public:
    template <typename Component, typename Backing>
    void begin(Backing &backing)
    {
        prefix<Component>(backing);

        if constexpr (logs_during_init<Component>)
            KPRINTLN("");
    }

    template <typename Component, typename Backing>
    void ok(Backing &backing)
    {
        if constexpr (logs_during_init<Component>)
            prefix<Component>(backing);

        align(sizeof("OK") - 1);
        KPRINTLN("\x1b[32mOK\x1b[0m");
    }

    template <typename Component, typename Backing>
    void fail(Backing &backing, init_error error)
    {
        if constexpr (logs_during_init<Component>)
            prefix<Component>(backing);

        align(sizeof("FAIL ()") - 1 + ::reflect::enum_name(error).size());
        KPRINTLN("\x1b[31mFAIL\x1b[0m ({})", error);
    }
};

struct silent_init_logger {
    template <typename Component, typename Backing>
    void begin(Backing & /*unused*/)
    {
    }

    template <typename Component, typename Backing>
    void ok(Backing & /*unused*/)
    {
    }

    template <typename Component, typename Backing>
    void fail(Backing & /*unused*/, init_error /*unused*/)
    {
    }
};

template <typename Roots, typename Core = no_context>
bool run_init_graph_silent(Core core = {})
{
    silent_init_logger logger{};
    return detail::init_graph<Roots>::run(core, logger);
}

template <typename Roots, typename Core = no_context>
void run_init_graph_or_halt(Core core = {})
{
    default_init_logger logger{};
    if (detail::init_graph<Roots>::run(core, logger))
        return;

    arch::x86_64::cpu::halt();
}

template <typename Roots, typename Core>
bool run_core_graph(Core core)
{
    default_init_logger logger{};
    return detail::init_graph<Roots>::run_core(core, logger);
}

}  // namespace kernel::init

#endif  // DOOM_OS_KERNEL_INIT_INIT_HPP_
