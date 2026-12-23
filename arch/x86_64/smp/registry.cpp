#include "arch/x86_64/smp/registry.hpp"

#include <algorithm>
#include <span>

#include "kernel/acpi/madt.hpp"

namespace kernel::arch::x86_64::smp {

namespace {

using kernel::core::Err;
using kernel::core::Ok;
using kernel::init::init_error;

constexpr u32 CPUID_BASE = 0x01;
constexpr u32 CPUID_TOPOLOGY = 0x0B;
constexpr u32 XAPIC_ID_SHIFT = 24;
constexpr u32 XAPIC_BROADCAST = 0xFF;

[[nodiscard]] u32 get_apic_id()
{
    if (cpu::cpuid(0).eax >= CPUID_TOPOLOGY && cpu::cpuid(CPUID_TOPOLOGY).ebx != 0)
        return cpu::cpuid(CPUID_TOPOLOGY).edx;

    return cpu::cpuid(CPUID_BASE).ebx >> XAPIC_ID_SHIFT;
}

}  // namespace

kernel::init::init_result registry_component::build(registry &result)
{
    const auto     &madt = kernel::acpi::get_madt_info();
    const std::span cpus(madt.cpus.data(), madt.cpu_count);
    const u32       bsp = get_apic_id();

    if (bsp >= XAPIC_BROADCAST)
        return Err(init_error::HARDWARE_UNSUPPORTED);

    if (std::ranges::none_of(cpus, [bsp](const auto &e) { return e.enabled && e.apic_id == bsp; }))
        return Err(init_error::INVALID_BOOT_DATA);

    result.apic_ids_m[cpu::BSP_LOGICAL_ID] = bsp;
    result.count_m = 1;

    for (const auto &entry : cpus) {
        const std::span known(result.apic_ids_m.data(), result.count_m);

        if (!entry.enabled || std::ranges::contains(known, entry.apic_id))
            continue;

        if (entry.apic_id >= XAPIC_BROADCAST || result.count_m == cpu::MAX_CORE_COUNT)
            ++result.skipped_m;
        else
            result.apic_ids_m[result.count_m++] = entry.apic_id;
    }

    return Ok();
}

}  // namespace kernel::arch::x86_64::smp
