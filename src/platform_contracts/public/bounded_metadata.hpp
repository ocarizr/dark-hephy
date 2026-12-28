#pragma once

#include <filesystem>
#include <fstream>
#include <result/result.hpp>
#include <string>
#include <string_view>

namespace dh::platform
{
inline Result<std::string> read_metadata(const std::filesystem::path &path,
                                         std::string_view subject = "metadata")
{
    constexpr auto max_metadata_size = 16u * 1024u * 1024u;
    std::error_code status;
    const auto size = std::filesystem::file_size(path, status);
    if (status)
    {
        return Result<std::string>::failure(
            {ErrorCode::IoFailure, "Cannot read stable " + std::string(subject) + ": " + status.message()});
    }

    if (size > max_metadata_size)
    {
        return Result<std::string>::failure(
            {ErrorCode::InvalidInput, std::string(subject) + " exceeds the read limit"});
    }

    std::ifstream input(path, std::ios::binary);
    std::string text(static_cast<size_t>(size), '\0');
    if (!input.read(text.data(), static_cast<std::streamsize>(text.size())) ||
        input.peek() != std::char_traits<char>::eof() || input.bad())
    {
        return Result<std::string>::failure(
            {ErrorCode::IoFailure, "Cannot read stable " + std::string(subject)});
    }

    input.clear();
    input.close();
    if (!input)
    {
        return Result<std::string>::failure({ErrorCode::IoFailure, "Cannot close " + std::string(subject)});
    }

    if (text.starts_with("\xEF\xBB\xBF"))
    {
        text.erase(0, 3);
    }

    return Result<std::string>::success(std::move(text));
}
} // namespace dh::platform
