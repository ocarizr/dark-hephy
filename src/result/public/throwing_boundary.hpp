#pragma once

#include <result/result.hpp>
#include <stdexcept>
#include <utility>

namespace dh::legacy
{
// Temporary adapters for consumers whose exception-based APIs migrate in CPP-10 through CPP-12.
[[noreturn]] inline void throw_result_error(const Error &error)
{
    if (error.code == ErrorCode::InvalidInput)
    {
        throw std::invalid_argument(error.message);
    }

    if (error.code == ErrorCode::InvalidState)
    {
        throw std::logic_error(error.message);
    }

    throw std::runtime_error(error.message);
}

template <typename T> T value_or_throw(Result<T> result)
{
    if (const auto *error = result.error_if())
    {
        throw_result_error(*error);
    }

    return std::move(*result.value_if());
}

inline void value_or_throw(Result<void> result)
{
    if (const auto *error = result.error_if())
    {
        throw_result_error(*error);
    }
}

// Existing metadata consumers classify malformed JSON as a runtime failure.
template <typename T> T metadata_or_throw(Result<T> result)
{
    if (const auto *error = result.error_if())
    {
        throw std::runtime_error(error->message);
    }

    return std::move(*result.value_if());
}
} // namespace dh::legacy
