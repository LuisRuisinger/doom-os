#ifndef DOOM_OS_ARCH_X86_64_SMP_TRAMPOLINE_HPP_
#define DOOM_OS_ARCH_X86_64_SMP_TRAMPOLINE_HPP_

#include "arch/x86_64/low_memory/low_memory.hpp"
#include "arch/x86_64/mmu/mmu.hpp"
#include "kernel/core/cast.hpp"
#include "kernel/core/types.hpp"
#include "kernel/init/component.hpp"

extern "C" [[noreturn]] void smp_ap_entry(kernel::core::u32 logical_id);

namespace kernel::arch::x86_64::smp {

using kernel::core::paddr_t;
using kernel::core::u32;
using kernel::core::u64;
using kernel::core::u8;

struct trampoline_component;

class trampoline {
    u8     *window_m{};
    paddr_t base_m{};

    constexpr trampoline() = default;

    friend struct trampoline_component;
    friend class kernel::init::global_slot<trampoline_component>;

public:
    [[nodiscard]] u8 vector() const
    {
        return (base_m >> 12) as(u8);
    }

    void prepare(u32 logical_id, u64 stack_top) const;
};

struct trampoline_component
    : kernel::init::component<
          trampoline_component, trampoline, kernel::arch::x86_64::low_memory::component,
          kernel::arch::x86_64::mmu::component> {
    static constexpr auto *name = "TRAMPOLINE";

    static kernel::init::init_result install(
        trampoline &self, const kernel::arch::x86_64::low_memory::real_mode_area &area);

    template <typename View>
    static kernel::init::init_result init(View view)
    {
        return install(own(view), dep<kernel::arch::x86_64::low_memory::component>(view));
    }
};

}  // namespace kernel::arch::x86_64::smp

#endif  // DOOM_OS_ARCH_X86_64_SMP_TRAMPOLINE_HPP_
