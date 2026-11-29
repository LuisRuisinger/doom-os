#include "arch/x86_64/cpu/cpu.hpp"
#include "arch/x86_64/smp/trampoline.hpp"

extern "C" void smp_ap_entry(kernel::core::u32 logical_id)
{
    kernel::arch::x86_64::cpu::enter_core(logical_id);
    kernel::arch::x86_64::cpu::halt();
}
