#pragma once

#include <filesystem>
#include <models/operation.hpp>
#include <ostream>

namespace dh::cli
{
inline Result<void> output_status(const std::ostream &out)
{
    return out ? Result<void>::success()
               : Result<void>::failure({ErrorCode::IoFailure, "Cannot write command output"});
}

inline Result<std::string> display_path(const std::filesystem::path &path, bool generic = true)
{
    try
    {
        const auto bytes = generic ? path.generic_u8string() : path.u8string();
        return Result<std::string>::success(bytes.begin(), bytes.end());
    }
    catch (const std::filesystem::filesystem_error &error)
    {
        return Result<std::string>::failure({ErrorCode::IoFailure, error.what()});
    }
}

inline Result<std::string> native_display_path(const std::filesystem::path &path)
{
    try
    {
        return Result<std::string>::success(path.string());
    }
    catch (const std::filesystem::filesystem_error &error)
    {
        return Result<std::string>::failure({ErrorCode::IoFailure, error.what()});
    }
}
} // namespace dh::cli
