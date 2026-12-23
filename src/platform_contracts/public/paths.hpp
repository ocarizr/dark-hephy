#pragma once

#include <filesystem>
#include <models/utf8.hpp>
#include <result/result.hpp>
#include <string>
#include <string_view>

namespace dh::platform
{
inline Result<std::filesystem::path> path_from_utf8(std::string_view text)
{
    if (invalid_utf8(text))
    {
        return Result<std::filesystem::path>::failure({ErrorCode::IoFailure, "Cannot decode UTF-8 path"});
    }

    try
    {
        return Result<std::filesystem::path>::success(std::u8string(text.begin(), text.end()));
    }
    catch (const std::filesystem::filesystem_error &error)
    {
        return Result<std::filesystem::path>::failure(
            {ErrorCode::IoFailure, "Cannot decode UTF-8 path (" + error.code().message() + ")"});
    }
}

inline Result<std::string> path_to_utf8(const std::filesystem::path &path)
{
    try
    {
        const auto text = path.u8string();
        return Result<std::string>::success(text.begin(), text.end());
    }
    catch (const std::filesystem::filesystem_error &error)
    {
        return Result<std::string>::failure(
            {ErrorCode::IoFailure, "Cannot encode native path (" + error.code().message() + ")"});
    }
}
} // namespace dh::platform
