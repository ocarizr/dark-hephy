#include "command_binding.hpp"
#include <artifacts/models/file_evidence.hpp>
#include <artifacts/models/publication_options.hpp>
#include <perforce/source.hpp>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/process.hpp>

namespace dh::source_control
{
namespace
{
Result<fs::path> authorized_root(std::string_view path)
{
    constexpr auto denied = "Operator grant does not authorize this exact Perforce ZIP and client";
    auto granted = platform::environment_value("DARKHEPHY_P4_PUBLISH_PATH");
    if (auto *error = granted.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    if (!artifacts::valid_depot_path(path) || !path.ends_with(".zip") || *granted.value_if() != path)
    {
        return Result<fs::path>::failure({ErrorCode::InvalidInput, denied});
    }

    auto configured = platform::environment_value("DARKHEPHY_P4_PUBLISH_ROOT");
    if (auto *error = configured.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    if (!*configured.value_if())
    {
        return Result<fs::path>::failure({ErrorCode::InvalidInput, denied});
    }

    auto root = platform::path_from_utf8(**configured.value_if());
    if (auto *error = root.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    std::error_code status;
    if (!root.value_if()->is_absolute() || !fs::is_directory(*root.value_if(), status))
    {
        return Result<fs::path>::failure({ErrorCode::InvalidInput, denied});
    }

    auto physical = fs::canonical(*root.value_if(), status);
    if (status)
    {
        return Result<fs::path>::failure({ErrorCode::IoFailure, "Cannot resolve the publisher client root"});
    }

    return Result<fs::path>::success(std::move(physical));
}
} // namespace

Result<void> validate_archive_publication_grant(std::string_view path, const fs::path &output)
{
    auto physical = authorized_root(path);
    if (auto *error = physical.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    std::error_code status;
    const auto resolved = fs::weakly_canonical(output, status);
    if (status)
    {
        return Result<void>::failure({ErrorCode::IoFailure, "Cannot resolve the publisher output"});
    }

    auto workspace = detail::in_workspace(resolved);
    if (auto *error = workspace.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto inside = artifacts::contains_physical_path(*physical.value_if(), resolved);
    auto contains = artifacts::contains_physical_path(resolved, *physical.value_if());
    if (!inside || !contains)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Cannot compare the Perforce archive source and client"});
    }

    if (*workspace.value_if() || *inside.value_if() || *contains.value_if())
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput,
             "Publisher client, source client and output require separate directories"});
    }

    return Result<void>::success();
}
} // namespace dh::source_control
