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

public:
    [[nodiscard]] u64 frequency() const
    {
        return m_freq;
    }

    void delay_us(u64 microseconds) const;
};

struct component : kernel::init::component<component, clock> {
    static constexpr auto *name = "TSC";

    static kernel::init::init_result calibrate(clock &result);

    template <typename View>
    static kernel::init::init_result init(View view)
    {
        return calibrate(own(view));
    }

private:
    static clock &instance();

    friend struct kernel::init::resource_binding<component, kernel::init::no_context>;
};

}  // namespace kernel::arch::x86_64::tsc

template <>
struct kernel::init::resource_binding<
    kernel::arch::x86_64::tsc::component, kernel::init::no_context> {
    static kernel::arch::x86_64::tsc::clock &get(no_context & /*unused*/)
    {
        return kernel::arch::x86_64::tsc::component::instance();
    }
};

#endif  // DOOM_OS_ARCH_X86_64_TSC_TSC_HPP_
