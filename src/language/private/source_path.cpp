#include "source_path.hpp"
#include <platform_contracts/legacy/paths.hpp>

namespace dh::language
{
Result<std::filesystem::path> source_path(std::string_view path)
{
    try
    {
        return Result<std::filesystem::path>::success(from_utf8(path));
    }
    catch (const std::filesystem::filesystem_error &error)
    {
        return Result<std::filesystem::path>::failure({ErrorCode::IoFailure, error.what()});
    }
}

Result<std::string> display_path(const std::filesystem::path &path)
{
    try
    {
        return Result<std::string>::success(path_utf8(path));
    }
    catch (const std::filesystem::filesystem_error &error)
    {
        return Result<std::string>::failure({ErrorCode::IoFailure, error.what()});
    }
}
} // namespace dh::language
