#pragma once

#include <models/operation.hpp>
#include <stdexcept>

namespace dh::cli
{
// CPP-12 will propagate failures from rendering through the typed CLI outcome.
inline std::string_view rendered_name(Result<std::string_view> spelling)
{
    if (const auto *value = spelling.value_if())
    {
        return *value;
    }

    const auto &error = *spelling.error_if();
    if (error.code == ErrorCode::InvalidInput)
    {
        throw std::invalid_argument(error.message);
    }

    throw std::logic_error(error.message);
}
} // namespace dh::cli
