#pragma once

#include <models/operation.hpp>
#include <stdexcept>
#include <utility>

namespace dh::cli
{
// CPP-12 will propagate failures from rendering through the typed CLI outcome.
template <typename T> T rendered_name(Result<T> spelling)
{
    if (auto *value = spelling.value_if())
    {
        return std::move(*value);
    }

    const auto &error = *spelling.error_if();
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
} // namespace dh::cli
