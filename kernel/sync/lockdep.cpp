#ifdef DOOM_OS_LOCKDEP

// =================================================================================================
// Kernel files
// =================================================================================================

#    include "arch/x86_64/cpu/cpu.hpp"
#    include "kernel/core/types.hpp"
#    include "kernel/core/utils/array.hpp"
#    include "kernel/debug/kpanic.hpp"
#    include "kernel/sync/ranked_lock.hpp"

namespace kernel::sync::lockdep {

namespace {

namespace cpu = kernel::arch::x86_64::cpu;

using kernel::core::usize;

// Ranks strictly fall, so the graph's depth bounds the nesting: 9 today.
constexpr usize MAX_DEPTH = 16;

/**
 * @brief Locks one core holds, on its own cache line.
 */
struct alignas(cpu::CACHE_LINE_SIZE) core_state {
    kernel::core::utils::array<u32, MAX_DEPTH> ranks;  // in the order taken, so the last is lowest
    usize                                      depth;  // entries in use
};

// By logical id. Needs no lock: a core only touches its own entry, and only with interrupts off.
constinit kernel::core::utils::array<core_state, cpu::MAX_CORE_COUNT> m_cores{};

[[nodiscard]] core_state &this_core()
{
    return m_cores[cpu::current_core()];
}

// Rank of the lock taken last, NOTHING_HELD if there is none.
[[nodiscard]] u32 innermost(const core_state &core)
{
    return core.depth == 0 ? NOTHING_HELD : core.ranks[core.depth - 1];
}

}  // namespace

void acquire(u32 rank)
{
    if (cpu::interrupts_enabled())
        KPANIC("lockdep: rank {} taken with interrupts on", rank);

    core_state &core = this_core();

    if (rank >= innermost(core))
        KPANIC("lockdep: rank {} taken while holding rank {}", rank, innermost(core));

    if (core.depth == MAX_DEPTH)
        KPANIC("lockdep: more than {} locks held", MAX_DEPTH);

    core.ranks[core.depth++] = rank;
}

void release(u32 rank)
{
    core_state &core = this_core();

    if (core.depth == 0 || innermost(core) != rank)
        KPANIC("lockdep: rank {} released, but it was not taken last", rank);

    --core.depth;
}

void expect_none()
{
    const core_state &core = this_core();

    if (core.depth != 0)
        KPANIC("lockdep: rank {} held where no lock should be", innermost(core));
}

void expect_innermost(u32 rank)
{
    const core_state &core = this_core();

    if (core.depth == 0 || innermost(core) != rank)
        KPANIC("lockdep: rank {} claimed as held, but it was not taken last", rank);
}

}  // namespace kernel::sync::lockdep

#endif  // DOOM_OS_LOCKDEP
