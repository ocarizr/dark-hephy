#pragma once
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

namespace dh::platform
{
inline std::string read_metadata(const std::filesystem::path &path)
{
    constexpr auto max_metadata_size = 16u * 1024u * 1024u;
    const auto size = std::filesystem::file_size(path);
    if (size > max_metadata_size)
    {
        throw std::runtime_error("Unreal metadata exceeds the read limit");
    }

    std::ifstream input(path, std::ios::binary);
    std::string text(static_cast<size_t>(size), '\0');
    if (!input.read(text.data(), static_cast<std::streamsize>(text.size())) ||
        input.peek() != std::char_traits<char>::eof() || input.bad())
    {
        throw std::runtime_error("Cannot read stable Unreal metadata");
    }

    if (text.starts_with("\xEF\xBB\xBF"))
    {
        text.erase(0, 3);
    }

    return text;
}
} // namespace dh::platform
