#ifndef DOOM_OS_ARCH_X86_64_SMP_REGISTRY_HPP_
#define DOOM_OS_ARCH_X86_64_SMP_REGISTRY_HPP_

#include "arch/x86_64/cpu/cpu.hpp"
#include "kernel/acpi/acpi.hpp"
#include "kernel/core/types.hpp"
#include "kernel/core/utils/array.hpp"
#include "kernel/init/component.hpp"

namespace kernel::arch::x86_64::smp {

using kernel::core::u32;

struct registry_component;

class registry {
    kernel::core::utils::array<u32, cpu::MAX_CORE_COUNT> apic_ids_m{};
    u32                                                  count_m{};
    u32                                                  skipped_m{};

    constexpr registry() = default;

    [[nodiscard]] bool contains(u32 apic_id) const;

    friend struct registry_component;
    friend class kernel::init::global_slot<registry_component>;

public:
    [[nodiscard]] u32 count() const
    {
        return count_m;
    }

    [[nodiscard]] u32 skipped() const
    {
        return skipped_m;
    }

    [[nodiscard]] u32 apic_id(u32 logical_id) const
    {
        return apic_ids_m[logical_id];
    }
};

struct registry_component
    : kernel::init::component<registry_component, registry, kernel::acpi::component> {
    static constexpr auto *name = "SMP_REGISTRY";

    static kernel::init::init_result build(registry &result);

    template <typename View>
    static kernel::init::init_result init(View view)
    {
        return build(own(view));
    }
};

}  // namespace kernel::arch::x86_64::smp

#endif  // DOOM_OS_ARCH_X86_64_SMP_REGISTRY_HPP_
