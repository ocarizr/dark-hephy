#pragma once

#include <filesystem>
#include <result/result.hpp>
#include <string>

namespace dh::platform
{
inline std::string generic_path_utf8(const std::filesystem::path &path)
{
    const auto value = path.generic_u8string();
    return {value.begin(), value.end()};
}

inline Result<std::string> generic_path_to_utf8(const std::filesystem::path &path)
{
    try
    {
        const auto value = path.generic_u8string();
        return Result<std::string>::success(value.begin(), value.end());
    }
    catch (const std::filesystem::filesystem_error &error)
    {
        return Result<std::string>::failure(
            {ErrorCode::IoFailure, "Cannot encode native path (" + error.code().message() + ")"});
    }
}

inline Result<std::filesystem::path> absolute_publication_path(const std::filesystem::path &path)
{
    std::error_code status;
    auto absolute = std::filesystem::absolute(path, status).make_preferred();
    if (status)
    {
        auto name = generic_path_to_utf8(path);
        auto message = status.message();
        if (name)
        {
            message += ": " + *name.value_if();
        }

        return Result<std::filesystem::path>::failure({ErrorCode::IoFailure, std::move(message)});
    }

    return Result<std::filesystem::path>::success(std::move(absolute));
}

enum class PathKind
{
    Missing,
    Directory,
    File,
};

Result<PathKind> inspect_path(const std::filesystem::path &path);
bool is_share_root(const std::filesystem::path &path);
bool host_path_less(const std::filesystem::path &left, const std::filesystem::path &right);
bool same_path_component(const std::filesystem::path &left, const std::filesystem::path &right);
} // namespace dh::platform
