#include "darkhephy/perforce/perforce_source.hpp"
#include "perforce_binding.hpp"
#include <darkhephy/artifacts/artifact_file_evidence.hpp>
#include <darkhephy/artifacts/artifact_options.hpp>
#include <darkhephy/platform_contracts/paths.hpp>

namespace dh::source_control
{
using namespace detail;

void validate_archive_publication_grant(std::string_view path, const fs::path &output)
{
    const auto root = from_utf8(setting("DARKHEPHY_P4_PUBLISH_ROOT"));
    if (!artifacts::valid_depot_path(path) || path != setting("DARKHEPHY_P4_PUBLISH_PATH") ||
        !path.ends_with(".zip") || !root.is_absolute() || !fs::is_directory(root))
    {
        throw std::invalid_argument("Operator grant does not authorize this exact Perforce ZIP and client");
    }

    const auto physical = fs::canonical(root);
    const auto resolved = fs::weakly_canonical(output);
    if (in_workspace(resolved) || artifacts::contains_physical_path(physical, resolved) ||
        artifacts::contains_physical_path(resolved, physical))
    {
        throw std::invalid_argument(
            "Publisher client, source client and output require separate directories");
    }
}

} // namespace dh::source_control
