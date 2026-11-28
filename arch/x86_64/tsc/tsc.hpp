#ifndef DOOM_OS_ARCH_X86_64_TSC_TSC_HPP_
#define DOOM_OS_ARCH_X86_64_TSC_TSC_HPP_

#include "kernel/core/types.hpp"
#include "kernel/init/component.hpp"

namespace kernel::arch::x86_64::tsc {

using kernel::core::u64;

struct component;

class clock {
    u64 m_freq = 0;

    constexpr clock() = default;

    friend struct component;
    friend class kernel::init::global_slot<component>;

public:
    [[nodiscard]] u64 frequency() const
    {
        return m_freq;
    }

    void delay_us(u64 microseconds) const;
};

struct component : kernel::init::component<component, clock> {
    using scope = kernel::init::global;
    static constexpr auto *name = "TSC";

    static kernel::init::init_result calibrate(clock &result);

    template <typename View>
    static kernel::init::init_result init(View view)
    {
        return calibrate(own(view));
    }
};

}  // namespace kernel::arch::x86_64::tsc

#endif  // DOOM_OS_ARCH_X86_64_TSC_TSC_HPP_
