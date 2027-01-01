#ifndef DOOM_OS_ARCH_X86_64_MMU_TLB_HPP_
#define DOOM_OS_ARCH_X86_64_MMU_TLB_HPP_

#include "arch/x86_64/lapic/lapic.hpp"
#include "kernel/init/component.hpp"

/**
 * @brief Keeps the TLBs of all cores consistent with the page tables.
 *
 * A core can't flush the TLB of another one, so it asks by interrupt and waits. Two numbers tell
 * when that is done: each shootdown() raises a generation, and each core publishes the generation
 * it read right before its last flush. Once a core has published the new one, its flush came after
 * the change, and entries that are not present are never cached again (Intel SDM 3A, 5.10.4.3).
 */
namespace kernel::arch::x86_64::mmu::tlb {

struct component
    : kernel::init::component<
          component, kernel::init::no_resource, kernel::arch::x86_64::lapic::component> {
    static constexpr auto *name = "TLB";

    static kernel::init::init_result init_request();

    template <typename View>
    static kernel::init::init_result init(View /*unused*/)
    {
        return init_request();
    }
};

/**
 * @brief Empties the TLB of this core. Needed once after lapic::go_online(), since shootdowns
 * before that did not reach this core.
 *
 * @pre Interrupts are off: a request in between could publish a newer generation.
 */
void flush();

/**
 * @brief Returns once no core can use a translation that was removed or changed before the call.
 *
 * @pre The core holds no lock. Another core could be waiting for that lock with interrupts off, and
 *      would never answer. Interrupts may be off, since this core flushes before it waits.
 */
void shootdown();

}  // namespace kernel::arch::x86_64::mmu::tlb

#endif  // DOOM_OS_ARCH_X86_64_MMU_TLB_HPP_
