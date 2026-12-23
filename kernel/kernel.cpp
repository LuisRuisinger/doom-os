#include "kernel/kernel.hpp"

// =================================================================================================
// Kernel files
// =================================================================================================

#include "kernel/debug/kpanic.hpp"
#include "kernel/init/init.hpp"
#include "platform/platform.hpp"

extern "C" [[noreturn]] void doom_os_start_application();

namespace kernel {

void kernel_main()
{
    const auto bsp = kernel::platform::enter_bsp();

    kernel::init::run_init_graph_silent<kernel::platform::early_boot_roots>();
    kernel::init::run_init_graph_or_halt<kernel::platform::boot_roots>(bsp);

    // all cores are online
    // TLB shootdown
    // ack
    // snd registry command to each core

    doom_os_start_application();
}

bool kernel_ap_main(kernel::arch::x86_64::cpu::core core)
{
    return kernel::init::run_core_graph<kernel::platform::boot_roots>(core);
}

}  // namespace kernel
