#include "arch/x86_64/smp/registry.hpp"

#include "kernel/acpi/madt.hpp"

namespace kernel::arch::x86_64::smp {

namespace {

using kernel::core::Err;
using kernel::core::Ok;
using kernel::core::usize;
using kernel::init::init_error;

inline constexpr u32 CPUID_BASE = 0x01;
inline constexpr u32 CPUID_TOPOLOGY = 0x0B;
inline constexpr u32 XAPIC_ID_SHIFT = 24;
inline constexpr u32 XAPIC_BROADCAST = 0xFF;

[[nodiscard]] u32 own_apic_id()
{
    if (cpu::cpuid(0).eax >= CPUID_TOPOLOGY && cpu::cpuid(CPUID_TOPOLOGY).ebx != 0)
        return cpu::cpuid(CPUID_TOPOLOGY).edx;

    return cpu::cpuid(CPUID_BASE).ebx >> XAPIC_ID_SHIFT;
}

}  // namespace

bool registry::contains(u32 apic_id) const
{
    for (u32 i = 0; i < count_m; ++i)
        if (apic_ids_m[i] == apic_id)
            return true;

    return false;
}

kernel::init::init_result registry_component::build(registry &result)
{
    const auto &madt = kernel::acpi::get_madt_info();
    const u32   bsp = own_apic_id();

    if (bsp >= XAPIC_BROADCAST)
        return Err(init_error::HARDWARE_UNSUPPORTED);

    result.apic_ids_m[cpu::BSP_LOGICAL_ID] = bsp;
    result.count_m = 1;

    bool bsp_listed = false;

    for (usize i = 0; i < madt.cpu_count; ++i) {
        const auto &entry = madt.cpus[i];

        if (!entry.enabled)
            continue;

        if (entry.apic_id == bsp) {
            bsp_listed = true;
            continue;
        }

        if (result.contains(entry.apic_id))
            continue;

        if (entry.apic_id >= XAPIC_BROADCAST || result.count_m == cpu::MAX_CORE_COUNT) {
            ++result.skipped_m;
            continue;
        }

        result.apic_ids_m[result.count_m++] = entry.apic_id;
    }

    if (!bsp_listed)
        return Err(init_error::INVALID_BOOT_DATA);

    return Ok();
}

}  // namespace kernel::arch::x86_64::smp
