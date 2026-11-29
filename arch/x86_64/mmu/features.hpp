#ifndef DOOM_OS_ARCH_X86_64_MMU_FEATURES_HPP_
#define DOOM_OS_ARCH_X86_64_MMU_FEATURES_HPP_

namespace kernel::arch::x86_64::mmu {

void detect_paging_features();

void enable_no_execute();
void enable_core_paging_features();

[[nodiscard]] bool nx_supported();
[[nodiscard]] bool no_execute_active();
[[nodiscard]] bool global_pages_supported();
[[nodiscard]] bool gib_pages_supported();

}  // namespace kernel::arch::x86_64::mmu

#endif  // DOOM_OS_ARCH_X86_64_MMU_FEATURES_HPP_
