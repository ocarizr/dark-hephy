#include "command_binding.hpp"
#include <perforce/source.hpp>
#include <platform_contracts/process.hpp>

namespace dh::source_control
{
using namespace detail;

Result<bool> perforce_selected(const fs::path &path, bool git_detected, bool permit_external_git)
{
    auto configured = platform::environment_value(source_binding);
    if (auto *error = configured.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto binding = std::move(*configured.value_if()).value_or("");
    if (!binding.empty() && binding != "perforce" && binding != "git" && binding != "directory")
    {
        return Result<bool>::failure(
            {ErrorCode::DependencyFailure, "DARKHEPHY_SOURCE must select perforce, git or directory"});
    }

    auto workspace = in_workspace(path);
    if (auto *error = workspace.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const bool mapped = *workspace.value_if();
    if (binding.empty() && mapped && git_detected)
    {
        return Result<bool>::failure(
            {ErrorCode::DependencyFailure,
             "Both Git and Perforce were detected. Set the operator source binding"});
    }

    return Result<bool>::success(binding == "perforce" ? mapped || !git_detected || !permit_external_git
                                                       : binding.empty() && mapped);
}

} // namespace dh::source_control
