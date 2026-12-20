#pragma once
#include <darkhephy/models/utf8.hpp>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace dh
{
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
