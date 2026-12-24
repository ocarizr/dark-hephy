#pragma once

#include <platform_contracts/paths.hpp>

namespace dh
{
// CPP-11 and CPP-12 consumers still use the native filesystem exception contract.
inline std::filesystem::path from_utf8(std::string_view text)
{
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

inline std::string path_utf8(const std::filesystem::path &path)
{
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}
} // namespace dh
