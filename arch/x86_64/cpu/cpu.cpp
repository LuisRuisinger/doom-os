#include "arch/x86_64/cpu/cpu.hpp"

#include "arch/x86_64/cpu/registers.hpp"
#include "kernel/core/cast.hpp"
#include "kernel/core/utils/array.hpp"

namespace kernel::arch::x86_64::cpu {

namespace {

using kernel::core::uptr;

constinit kernel::core::utils::array<core_block, MAX_CORE_COUNT> m_core_blocks{};

}  // namespace

core enter_core(u32 logical_id)
{
    if (logical_id >= MAX_CORE_COUNT)
        halt();

    core_block &block = m_core_blocks[logical_id];

    block.self = &block;
    block.logical_id = logical_id;

    write_msr(MSR_GS_BASE, &block as(uptr));

    return {logical_id};
}

}  // namespace kernel::arch::x86_64::cpu
