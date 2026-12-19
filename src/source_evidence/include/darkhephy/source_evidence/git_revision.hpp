#pragma once
#include <string_view>

namespace dh::source_control
{
// Borrows a Git object name from the provider or a qualified build identity.
struct GitRevisionView
{
    std::string_view hex{};
    bool operator==(const GitRevisionView &) const = default;
};
} // namespace dh::source_control
