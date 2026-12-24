#include "command_binding.hpp"
#include <artifacts/models/file_evidence.hpp>
#include <charconv>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/process.hpp>

namespace dh::source_control
{
namespace fs = std::filesystem;

namespace detail
{
Result<std::string> setting(const char *name)
{
    auto value = platform::environment_value(name);
    if (auto *error = value.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    return Result<std::string>::success(std::move(*value.value_if()).value_or(""));
}

Result<std::int64_t> number(std::string_view value)
{
    if (value.empty())
    {
        return Result<std::int64_t>::failure(
            {ErrorCode::DependencyFailure, "Invalid numeric Perforce evidence"});
    }

    std::int64_t result = 0;
    const auto end = value.data() + value.size();
    const auto parsed = std::from_chars(value.data(), end, result);
    if (parsed.ec != std::errc{} || parsed.ptr != end || result <= 0)
    {
        return Result<std::int64_t>::failure(
            {ErrorCode::DependencyFailure, "Invalid numeric Perforce evidence"});
    }

    return Result<std::int64_t>::success(result);
}

Result<bool> in_workspace(const fs::path &path)
{
    auto configured = platform::environment_value(workspace_setting);
    if (auto *error = configured.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    if (!*configured.value_if() || path.empty())
    {
        return Result<bool>::success(false);
    }

    auto root = platform::path_from_utf8(**configured.value_if());
    if (auto *error = root.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    if (!root.value_if()->is_absolute())
    {
        return Result<bool>::success(false);
    }

    std::error_code status;
    const auto canonical = fs::weakly_canonical(*root.value_if(), status);
    if (status)
    {
        return Result<bool>::failure({ErrorCode::IoFailure, "Cannot inspect the Perforce workspace root"});
    }

    const auto resolved = fs::weakly_canonical(path, status);
    if (status)
    {
        return Result<bool>::failure(
            {ErrorCode::IoFailure, "Cannot inspect the path for Perforce source selection"});
    }

    auto contains = artifacts::contains_physical_path(canonical, resolved);
    if (!contains)
    {
        return Result<bool>::failure(
            {ErrorCode::IoFailure, "Cannot inspect the path for Perforce source selection"});
    }

    return contains;
}

} // namespace detail
} // namespace dh::source_control
