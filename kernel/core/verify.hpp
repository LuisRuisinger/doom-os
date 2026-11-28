#ifndef DOOM_OS_KERNEL_CORE_VERIFY_HPP_
#define DOOM_OS_KERNEL_CORE_VERIFY_HPP_

#ifdef DOOM_OS_VERIFY

#    include <type_traits>

#    define KASSUME(cond)     __ESBMC_assume(cond)
#    define KPROVE(cond, msg) __ESBMC_assert(cond, msg)

// unwind is read by the proof runner, not by the compiler
#    define KPROOF(name, unwind) extern "C" void doom_os_proof_##name()

namespace kernel::core::verify {

template <typename T>
[[nodiscard]] T any()
{
    static_assert(std::is_trivially_default_constructible_v<T>);

    T value;  // ESBMC treats indeterminate locals as nondeterministic
    return value;
}

}  // namespace kernel::core::verify

#endif  // DOOM_OS_VERIFY

#endif  // DOOM_OS_KERNEL_CORE_VERIFY_HPP_
