#include "command_binding.hpp"
#include <artifacts/models/file_evidence.hpp>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/process.hpp>

namespace dh::source_control
{
namespace fs = std::filesystem;

namespace detail
{
std::string setting(const char *name)
{
    auto value = platform::environment_value(name);
    if (auto *error = value.error_if())
    {
        throw std::runtime_error(error->message);
    }

    return std::move(*value.value_if()).value_or("");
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

    return Result<bool>::success(artifacts::contains_physical_path(canonical, resolved));
}

} // namespace detail
} // namespace dh::source_control
