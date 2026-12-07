#pragma once
#include <filesystem>
#include <string_view>

namespace dh
{
inline std::filesystem::path from_utf8(std::string_view text)
{
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}
} // namespace dh
