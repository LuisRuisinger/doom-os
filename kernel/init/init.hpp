#ifndef DOOM_OS_KERNEL_INIT_INIT_HPP_
#define DOOM_OS_KERNEL_INIT_INIT_HPP_

#include "arch/x86_64/cpu/cpu.hpp"
#include "kernel/debug/kprint.hpp"
#include "kernel/init/component.hpp"
#include "kernel/init/init_graph.hpp"

namespace kernel::init {

struct default_init_logger {
    template <typename Component, typename Backing>
    void begin(Backing &backing)
    {
        if constexpr (requires { backing.logical_id; })
            KPRINTLN("[init][core {}] {}", backing.logical_id, Component::name);
        else
            KPRINTLN("[init] {}", Component::name);
    }

    template <typename Component, typename Backing>
    void ok(Backing &backing)
    {
        if constexpr (requires { backing.logical_id; })
            KPRINTLN("[init][core {}] {}: OK", backing.logical_id, Component::name);
        else
            KPRINTLN("[init] {}: OK", Component::name);
    }

    template <typename Component, typename Backing>
    void fail(Backing &backing, init_error error)
    {
        if constexpr (requires { backing.logical_id; })
            KPRINTLN("[init][core {}] {}: FAIL ({})", backing.logical_id, Component::name, error);
        else
            KPRINTLN("[init] {}: FAIL ({})", Component::name, error);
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
