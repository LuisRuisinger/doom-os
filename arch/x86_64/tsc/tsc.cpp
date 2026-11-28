#include "arch/x86_64/tsc/tsc.hpp"

#include <algorithm>
#include <limits>

#include "arch/x86_64/cpu/cpu.hpp"
#include "arch/x86_64/pit/pit.hpp"
#include "kernel/core/utils/bits.hpp"

namespace kernel::arch::x86_64::tsc {

namespace {

using kernel::core::u16;
using kernel::core::u32;
using kernel::core::usize;
using kernel::init::init_error;

constexpr u64   US_PER_SECOND = 1'000'000;
constexpr u16   CALIBRATION_TICKS = pit::FREQUENCY / 100;
constexpr usize CALIBRATION_RUNS = 5;
constexpr usize POLL_LIMIT = 1'000'000;

[[nodiscard]] u64 read()
{
    u32 l;
    u32 h;

    asm volatile("rdtsc" : "=a"(l), "=d"(h));
    return (u64{h} << core::utils::bit_width<u32>()) | l;
}

[[nodiscard]] u64 measure()
{
    pit::arm_one_shot(CALIBRATION_TICKS);

    const u64 start = read();
    for (usize poll = 0; poll < POLL_LIMIT; ++poll) {
        if (pit::expired())
            return read() - start;
    }

    return 0;
}

}  // namespace

void clock::delay_us(u64 ms) const
{
    const u64 w = ms / US_PER_SECOND;
    const u64 p = ms % US_PER_SECOND;
    const u64 ticks = (w * m_freq) + (((p * m_freq) + US_PER_SECOND - 1) / US_PER_SECOND);
    const u64 start = read();

    while (read() - start < ticks)
        cpu::relax();
}

clock &component::instance()
{
    static constinit clock instance{};
    return instance;
}

kernel::init::init_result component::calibrate(clock &result)
{
    u64 best = std::numeric_limits<u64>::max();

    for (usize r = 0; r < CALIBRATION_RUNS; ++r) {
        const u64 ticks = measure();

        if (ticks == 0)
            return kernel::core::Err(init_error::HARDWARE_UNSUPPORTED);

        best = std::min(best, ticks);
    }

    result.m_freq = best * pit::FREQUENCY / CALIBRATION_TICKS;
    return kernel::core::Ok();
}

}  // namespace kernel::arch::x86_64::tsc
