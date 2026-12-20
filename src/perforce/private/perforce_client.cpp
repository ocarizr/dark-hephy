#include "perforce_binding.hpp"
#include <darkhephy/artifacts/artifact_file_evidence.hpp>
#include <darkhephy/platform_contracts/paths.hpp>
#include <darkhephy/platform_contracts/process.hpp>

namespace dh::source_control
{
namespace fs = std::filesystem;

namespace detail
{
std::string setting(const char *name)
{
    return platform::environment_value(name).value_or("");
}

bool in_workspace(const fs::path &path)
{
    const auto root = from_utf8(setting(workspace_setting));
    return root.is_absolute() && !path.empty() &&
           artifacts::contains_physical_path(fs::weakly_canonical(root), fs::weakly_canonical(path));
}

} // namespace detail
} // namespace dh::source_control
