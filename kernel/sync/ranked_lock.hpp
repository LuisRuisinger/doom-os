#ifndef DOOM_OS_KERNEL_SYNC_RANKED_LOCK_HPP_
#define DOOM_OS_KERNEL_SYNC_RANKED_LOCK_HPP_

// =================================================================================================
// Standard library
// =================================================================================================

#include <algorithm>
#include <type_traits>

// =================================================================================================
// Kernel files
// =================================================================================================

#include "arch/x86_64/cpu/cpu.hpp"
#include "kernel/core/types.hpp"
#include "kernel/sync/atomic.hpp"

/*
 * Spinlocks whose order comes from the component graph.
 *
 * Every lock belongs to a component, and its rank is the depth of that component in the dependency
 * graph. A core may only wait for a lock that ranks below every lock it holds, so locks are taken
 * walking down the graph, and no set of cores can wait for each other in a circle.
 *
 * The compiler checks the order through proofs, objects whose type says what the core holds:
 *
 *   irq_guard const irq;               // held<NOTHING_HELD>
 *   guard const vmm(irq, m_lock);      // held<6>: needs a proof above 6, irq is one
 *   pmm::alloc(vmm);                   // converts to may_lock<pmm::component>, since 6 > 5
 *
 * A function that takes its component's lock asks its caller for a may_lock<component>. A function
 * that needs the lock to be held already asks for the guard itself.
 *
 * A component starts with one lock, private to its .cpp, and is split only once measurements show
 * that cores wait for it. A core holds at most one of a component's locks at a time: to move
 * something between two objects, take it out under the first lock, release that, and put it in
 * under the second.
 *
 * Two mistakes still compile, and only lockdep finds them, at runtime:
 * - Passing on an older proof while a newer guard is alive. Always pass the newest one.
 * - Opening an irq_guard below a function that already holds a lock.
 */
namespace kernel::sync {

using kernel::core::u32;

/**
 * @brief Rank in the proof of a core that holds no lock: above the rank of every component.
 */
inline constexpr u32 NOTHING_HELD = ~u32{0};

namespace detail {

template <typename Component>
struct graph_depth;

/**
 * @brief Depth of the deepest component in a dependency list.
 *
 * @tparam List Type list holding the dependencies, kernel::init::type_list.
 * @tparam Deps The dependencies.
 * @return The depth, 0 for an empty list.
 */
template <template <typename...> class List, typename... Deps>
consteval u32 deepest(List<Deps...> /*unused*/)
{
    return std::max({u32{0}, graph_depth<Deps>::value...});
}

/**
 * @brief Length of the longest path from a component down to one without dependencies.
 *
 * @tparam Component Component of the init graph. The graph must have no cycle.
 */
template <typename Component>
struct graph_depth {
    static constexpr u32 value = 1 + deepest(typename Component::deps{});
};

}  // namespace detail

/**
 * @brief Rank of every lock a component owns.
 *
 * 1 without dependencies, otherwise one more than the deepest dependency. So a component always
 * ranks above everything it depends on, directly or not.
 *
 * @tparam Owner Component that owns the lock.
 */
template <typename Owner>
inline constexpr u32 rank_of = detail::graph_depth<Owner>::value;

// =================================================================================================
// Lockdep: runtime check of what the proofs claim
// =================================================================================================

/**
 * Each core keeps a stack of the ranks it holds, and a violation panics. Only built with
 * DOOM_OS_LOCKDEP, otherwise every call is empty. Relies on cpu::current_core(), so a core must
 * have passed cpu::enter_core() before it takes its first lock.
 */
namespace lockdep {

/**
 * @brief Records a lock. Called before waiting for it, so a wrong order panics instead of hanging.
 *
 * Panics if interrupts are on, or if a held lock ranks at or below rank.
 *
 * @param rank Rank of the lock about to be taken.
 */
void acquire(u32 rank);

/**
 * @brief Removes a lock from the record.
 *
 * Panics if it is not the lock taken last.
 *
 * @param rank Rank of the released lock.
 */
void release(u32 rank);

/**
 * @brief Checks the claim that this core holds no lock. Panics if it does.
 */
void expect_none();

/**
 * @brief Checks the claim that a lock of this rank is the one taken last. Panics if it is not.
 *
 * @param rank Claimed rank.
 */
void expect_innermost(u32 rank);

#ifndef DOOM_OS_LOCKDEP
inline void acquire(u32 /*unused*/)
{
}

inline void release(u32 /*unused*/)
{
}

inline void expect_none()
{
}

inline void expect_innermost(u32 /*unused*/)
{
}
#endif

}  // namespace lockdep

// =================================================================================================
// Proofs
// =================================================================================================

/**
 * @brief Proof that on this core interrupts are off and no held lock ranks below Lowest.
 *
 * Base of the guards, which are the only way to get one. Neither copyable nor movable: it is true
 * only for as long as its guard lives.
 *
 * @tparam Lowest Rank of the lowest lock held, NOTHING_HELD if there is none.
 */
template <u32 Lowest>
class held {
protected:
    held() = default;
    ~held() = default;

public:
    held(const held &) = delete;
    held(held &&) = delete;
    held &operator=(const held &) = delete;
    held &operator=(held &&) = delete;
};

/**
 * @brief Permission to take the locks of a component: everything held ranks above it.
 *
 * What a locking function takes as its first parameter. Callers pass the proof they have and the
 * compiler converts it, or rejects the call if the order is wrong. Empty, so passed by value.
 *
 * @tparam Owner Component whose locks may be taken.
 */
template <typename Owner>
class may_lock {
public:
    /**
     * @brief Converts the proof of a guard. Implicit, so that callers just pass their guard.
     *
     * @tparam Lowest Rank of the lowest lock held, must be above the rank of Owner.
     */
    template <u32 Lowest>
        requires(Lowest > rank_of<Owner>)
    may_lock(const held<Lowest> & /*proof*/)
    {
    }

    /**
     * @brief Converts the permission for another component, to pass on one's own.
     *
     * @tparam Other Component of the same rank or above: what is held ranks above Other, so it
     *               ranks above Owner as well.
     */
    template <typename Other>
        requires(rank_of<Other> >= rank_of<Owner>)
    may_lock(const may_lock<Other> & /*proof*/)
    {
    }
};

/**
 * @brief Turns interrupts off for its scope. Where every chain of locks starts.
 *
 * A handler that interrupts a critical section and wants the same lock would wait forever for the
 * core it runs on, so every lock is held with interrupts off.
 *
 * Restores the previous state instead of turning interrupts on, since all of boot runs with them
 * off. That is also why "interrupts are off" never means "a lock is held".
 *
 * For a single call, pass a temporary: vmm::alloc(irq_guard{}, ...) restores them right after it.
 *
 * @pre The core holds no lock. Unchecked without lockdep.
 */
class irq_guard : public held<NOTHING_HELD> {
    // =============================================================================================
    // Data members
    // =============================================================================================

    bool m_restore;  // interrupts were on before

public:
    irq_guard();
    ~irq_guard();

    /**
     * @brief Not copyable or movable.
     */
    irq_guard(const irq_guard &) = delete;
    irq_guard(irq_guard &&) = delete;
    irq_guard &operator=(const irq_guard &) = delete;
    irq_guard &operator=(irq_guard &&) = delete;
};

/**
 * @brief Claims that a lock of Owner is the one taken last, where no proof can be passed.
 *
 * Only for callbacks out of foreign code: dlmalloc calls back into the kernel with the heap lock
 * held, but can't hand the guard through. Takes no lock itself.
 *
 * @tparam Owner Component whose lock is held.
 * @pre The claim is true. Unchecked without lockdep.
 */
template <typename Owner>
class assume_held : public held<rank_of<Owner>> {
public:
    assume_held();
};

// =================================================================================================
// Lock
// =================================================================================================

template <typename Owner>
class guard;

/**
 * @brief Spinlock of one component. Only a guard can take it.
 *
 * A ticket lock: a core draws a number and waits until it is served, so cores get the lock in the
 * order they asked for it and none can starve. On its own cache line, so waiting for it doesn't
 * slow down access to the data next to it.
 *
 * @tparam Owner Component that owns the lock, which gives it its rank.
 */
template <typename Owner>
class alignas(kernel::arch::x86_64::cpu::CACHE_LINE_SIZE) ranked_spinlock {
    // =============================================================================================
    // Data members
    // =============================================================================================

    // Free while both are equal. Both wrap around, which is fine: only equality is ever compared.
    atomic<u32> m_next{0};     // ticket the next core draws
    atomic<u32> m_serving{0};  // ticket that holds the lock, written only by the holder

    /**
     * @brief Draws a ticket and spins until it is served.
     */
    void lock();

    /**
     * @brief Serves the next ticket. Only the holder may call it.
     */
    void unlock();

    friend class guard<Owner>;

public:
    constexpr ranked_spinlock() = default;

    /**
     * @brief Not copyable or movable: waiting cores hold its address.
     */
    ranked_spinlock(const ranked_spinlock &) = delete;
    ranked_spinlock(ranked_spinlock &&) = delete;
    ranked_spinlock &operator=(const ranked_spinlock &) = delete;
    ranked_spinlock &operator=(ranked_spinlock &&) = delete;
};

/**
 * @brief Holds a lock for its scope, and is the proof for taking the next one.
 *
 * Two locks of the same rank can't be held together, since a guard's own rank is not above itself.
 *
 * @tparam Owner Component that owns the lock, deduced from it.
 */
template <typename Owner>
class guard : public held<rank_of<Owner>> {
    // =============================================================================================
    // Data members
    // =============================================================================================

    ranked_spinlock<Owner> &m_lock;

public:
    /**
     * @brief Waits for the lock and takes it.
     *
     * @param proof Proof that the lock may be taken: the newest guard, or the caller's may_lock.
     * @param lock Lock to take, must outlive the guard.
     */
    guard(std::type_identity_t<may_lock<Owner>> proof, ranked_spinlock<Owner> &lock);

    /**
     * @brief Releases the lock.
     */
    ~guard();

    /**
     * @brief Not copyable or movable.
     */
    guard(const guard &) = delete;
    guard(guard &&) = delete;
    guard &operator=(const guard &) = delete;
    guard &operator=(guard &&) = delete;
};

// =================================================================================================
// Implementation
// =================================================================================================

inline irq_guard::irq_guard()
    : m_restore(kernel::arch::x86_64::cpu::interrupts_enabled())
{
    kernel::arch::x86_64::cpu::disable_interrupts();
    lockdep::expect_none();
}

inline irq_guard::~irq_guard()
{
    if (m_restore)
        kernel::arch::x86_64::cpu::enable_interrupts();
}

template <typename Owner>
assume_held<Owner>::assume_held()
{
    lockdep::expect_innermost(rank_of<Owner>);
}

template <typename Owner>
void ranked_spinlock<Owner>::lock()
{
    // Relaxed: drawing a ticket only decides the order. The acquire below pairs with the release
    // in unlock(), which makes everything the previous holder wrote visible.
    const u32 ticket = m_next.fetch_add(1, memory_order::RELAXED);

    while (m_serving.load(memory_order::ACQUIRE) != ticket)
        kernel::arch::x86_64::cpu::relax();
}

template <typename Owner>
void ranked_spinlock<Owner>::unlock()
{
    // Not a fetch_add: no other core writes m_serving while this one holds the lock.
    m_serving.store(m_serving.load(memory_order::RELAXED) + 1, memory_order::RELEASE);
}

template <typename Owner>
guard<Owner>::guard(std::type_identity_t<may_lock<Owner>> /*proof*/, ranked_spinlock<Owner> &lock)
    : m_lock(lock)
{
    lockdep::acquire(rank_of<Owner>);
    m_lock.lock();
}

template <typename Owner>
guard<Owner>::~guard()
{
    m_lock.unlock();
    lockdep::release(rank_of<Owner>);
}

}  // namespace kernel::sync

#endif  // DOOM_OS_KERNEL_SYNC_RANKED_LOCK_HPP_
