#ifndef DOOM_OS_KERNEL_CORE_RESULT_HPP_
#define DOOM_OS_KERNEL_CORE_RESULT_HPP_

#include "kernel/core/cast.hpp"
#include "kernel/debug/kpanic.hpp"

#ifndef CPP_RESULT_ERROR
#    define CPP_RESULT_ERROR(file__, line__, function__, message__)                         \
        do {                                                                                \
            ::kernel::debug::panic_register_frame __panic_frame{};                          \
            DOOM_OS_KPANIC_CAPTURE();                                                       \
            ::kernel::debug::kpanic(message__, &__panic_frame, file__, line__, function__); \
        } while (0)
#endif

#include <cpp/result/result.hpp>

namespace kernel::core {

using cpp::result::Err;
using cpp::result::Ok;
using cpp::result::Result;

template <typename T, typename... Args>
[[nodiscard]] auto Ok(Args &&...args)
{
    return cpp::result::wrapper::Ok<T>(cpp::result::compat::in_place, args as(Args &&)...);
}

template <typename E, typename... Args>
[[nodiscard]] auto Err(Args &&...args)
{
    return cpp::result::wrapper::Err<E>(cpp::result::compat::in_place, args as(Args &&)...);
}

}  // namespace kernel::core

#define KTRY(...)                                                                                  \
    __extension__({                                                                                \
        auto &&ktry_result_ = (__VA_ARGS__);                                                       \
        if (!ktry_result_.is_ok())                                                                 \
            return ::kernel::core::Err((ktry_result_ as(decltype(ktry_result_) &&)).unwrap_err()); \
        (ktry_result_ as(decltype(ktry_result_) &&)).unwrap();                                     \
    })

#endif  // DOOM_OS_KERNEL_CORE_RESULT_HPP_
