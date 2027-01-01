#ifndef DOOM_OS_ARCH_X86_64_SMP_BRINGUP_HPP_
#define DOOM_OS_ARCH_X86_64_SMP_BRINGUP_HPP_

#include "arch/x86_64/lapic/lapic.hpp"
#include "arch/x86_64/mmu/tlb.hpp"
#include "arch/x86_64/smp/registry.hpp"
#include "arch/x86_64/smp/trampoline.hpp"
#include "arch/x86_64/tsc/tsc.hpp"
#include "kernel/init/component.hpp"
#include "kernel/mm/vmm.hpp"

namespace kernel::arch::x86_64::smp {

struct bringup_component
    : kernel::init::component<
          bringup_component, kernel::init::no_resource, registry_component, trampoline_component,
          kernel::arch::x86_64::lapic::component, kernel::arch::x86_64::mmu::tlb::component,
          kernel::arch::x86_64::tsc::component, kernel::mm::vmm::component> {
    static constexpr auto *name = "SMP_BRINGUP";
    static constexpr bool  logs = true;

    static kernel::init::init_result start_all(
        const registry &cores, const trampoline &entry,
        const kernel::arch::x86_64::tsc::clock &clock);

    template <typename View>
    static kernel::init::init_result init(View view)
    {
        return start_all(
            dep<registry_component>(view),
            dep<trampoline_component>(view),
            dep<kernel::arch::x86_64::tsc::component>(view));
    }
};

}  // namespace kernel::arch::x86_64::smp

#endif  // DOOM_OS_ARCH_X86_64_SMP_BRINGUP_HPP_
