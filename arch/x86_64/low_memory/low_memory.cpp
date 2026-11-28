#include "arch/x86_64/low_memory/low_memory.hpp"

namespace kernel::arch::x86_64::low_memory {

using kernel::init::init_error;

real_mode_area &component::area()
{
    static constinit real_mode_area instance{};
    return instance;
}

kernel::init::init_result component::init_low_memory(real_mode_area &area)
{
    const auto base = kernel::mm::memblock::alloc(
        REAL_MODE_AREA_SIZE,
        kernel::mm::FRAME_SIZE,
        kernel::mm::FRAME_SIZE,
        LOW_MEMORY_END);

    if (base.is_err())
        return kernel::core::Err(init_error::NO_USABLE_MEMORY);

    if (kernel::mm::memblock::reserve(0, LOW_MEMORY_END).is_err())
        return kernel::core::Err(init_error::CAPACITY_EXCEEDED);

    area = real_mode_area(base.unwrap(), REAL_MODE_AREA_SIZE);
    return kernel::core::Ok();
}

}  // namespace kernel::arch::x86_64::low_memory
