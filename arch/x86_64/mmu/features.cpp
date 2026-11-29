#include "arch/x86_64/mmu/features.hpp"

#include "arch/x86_64/cpu/cpu.hpp"
#include "arch/x86_64/cpu/registers.hpp"

namespace kernel::arch::x86_64::mmu {

namespace {

namespace regs = kernel::arch::x86_64::cpu;

using kernel::core::u32;

inline constexpr u32 CPUID_BASE = 0x00000001;
inline constexpr u32 CPUID_EXTENDED_MAX = 0x80000000;
inline constexpr u32 CPUID_EXTENDED_FEATURES = 0x80000001;

inline constexpr u32 EDX_PAGE_GLOBAL_ENABLE = u32{1} << 13;
inline constexpr u32 EDX_NO_EXECUTE = u32{1} << 20;
inline constexpr u32 EDX_GIB_PAGES = u32{1} << 26;

bool m_nx_supported{};
bool m_global_pages_supported{};
bool m_gib_pages_supported{};

}  // namespace

void detect_paging_features()
{
    const u32 extended_max = regs::cpuid(CPUID_EXTENDED_MAX).eax;
    const u32 extended_edx =
        extended_max >= CPUID_EXTENDED_FEATURES ? regs::cpuid(CPUID_EXTENDED_FEATURES).edx : 0;

    m_nx_supported = (extended_edx & EDX_NO_EXECUTE) != 0;
    m_global_pages_supported = (regs::cpuid(CPUID_BASE).edx & EDX_PAGE_GLOBAL_ENABLE) != 0;
    m_gib_pages_supported = (extended_edx & EDX_GIB_PAGES) != 0;
}

void enable_no_execute()
{
    if (m_nx_supported)
        regs::write_msr(
            regs::MSR_EFER,
            regs::read_msr(regs::MSR_EFER) | regs::EFER_NO_EXECUTE_ENABLE);
}

void enable_core_paging_features()
{
    if (m_global_pages_supported)
        regs::write_cr4(regs::read_cr4() | regs::CR4_PAGE_GLOBAL_ENABLE);

    regs::write_cr0(regs::read_cr0() | regs::CR0_WRITE_PROTECT);
}

bool nx_supported()
{
    return m_nx_supported;
}

bool no_execute_active()
{
    return (regs::read_msr(regs::MSR_EFER) & regs::EFER_NO_EXECUTE_ENABLE) != 0;
}

bool global_pages_supported()
{
    return m_global_pages_supported;
}

bool gib_pages_supported()
{
    return m_gib_pages_supported;
}

}  // namespace kernel::arch::x86_64::mmu
