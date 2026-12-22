#include "darkhephy/artifacts/artifacts.hpp"
#include "artifact_manifest.hpp"
#include <darkhephy/platform_contracts/legacy/paths.hpp>
#include <darkhephy/platform_contracts/publication_paths.hpp>
#include <map>

namespace fs = std::filesystem;

namespace dh::artifacts
{
namespace
{
struct LessPath
{
    bool operator()(const fs::path &left, const fs::path &right) const
    {
        return platform::host_path_less(left, right);
    }
};

} // namespace

void validate_inventory(const FileInventory &files)
{
    if (files.empty())
    {
        throw std::invalid_argument("Artifact manifest has no files");
    }

    // Remember the original spelling of directory prefixes as well as files.
    std::map<fs::path, bool, LessPath> entries;
    for (const auto &[name, evidence] : files)
    {
        if (evidence.sha256.size() != sha256_bytes * 2 ||
            evidence.sha256.find_first_not_of(lower_hex) != std::string::npos)
        {
            throw std::invalid_argument("Invalid staged SHA-256 evidence: " + name);
        }

        fs::path prefix;
        std::string_view rest = name;
        for (;;)
        {
            const auto slash = rest.find('/');
            const auto component = rest.substr(0, slash);
            validate_path_component(component);
            prefix /= from_utf8(component);
            const bool file = slash == std::string_view::npos;
            const auto [entry, fresh] = entries.emplace(prefix, file);
            if (!fresh && (file || entry->second || entry->first.native() != prefix.native()))
            {
                throw std::invalid_argument("Colliding artifact manifest paths: " + name);
            }

            if (file)
            {
                break;
            }

            rest.remove_prefix(slash + 1);
        }
    }
}
} // namespace dh::artifacts
