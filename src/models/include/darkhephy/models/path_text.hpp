#pragma once

#include <filesystem>
#include <string>

namespace dh
{
inline std::string generic_path_utf8(const std::filesystem::path &path)
{
    const auto bytes = path.generic_u8string();
    return {bytes.begin(), bytes.end()};
}
} // namespace dh
