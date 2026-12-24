#include <algorithm>
#include <artifacts/contracts/file_readback.hpp>
#include <platform_contracts/legacy/paths.hpp>
#include <platform_contracts/publication_paths.hpp>
#include <result/throwing_boundary.hpp>
#include <stdexcept>

namespace fs = std::filesystem;

namespace dh::artifacts
{
void check_artifact_directories(const fs::path &path, bool must_exist)
{
    auto current = path.root_path();
    for (const auto &component : path.relative_path())
    {
        validate_path_component(platform::generic_path_utf8(component));
        current /= component;
        // GetFileAttributes does not handle bare UNC share roots.
        if (platform::is_share_root(current))
        {
            continue;
        }

        const auto kind = dh::legacy::value_or_throw(platform::inspect_path(current));
        if (kind == platform::PathKind::File || (must_exist && kind != platform::PathKind::Directory))
        {
            throw std::invalid_argument("Expected an artifact directory: " +
                                        platform::generic_path_utf8(current));
        }
    }
}

bool contains_path(const fs::path &root, const fs::path &candidate)
{
    auto position = candidate.begin();
    for (const auto &component : root)
    {
        if (position == candidate.end() || !platform::same_path_component(component, *position++))
        {
            return false;
        }
    }

    return true;
}

bool contains_physical_path(const fs::path &root, const fs::path &candidate)
{
    if (contains_path(root, candidate))
    {
        return true;
    }

    // Compare existing ancestors as filesystem objects. Drive letters, UNC spellings
    // and Windows short names may refer to a directory with a different lexical path.
    for (auto current = candidate; !current.empty(); current = current.parent_path())
    {
        std::error_code ignored;
        if (fs::equivalent(root, current, ignored))
        {
            return true;
        }

        if (current == current.root_path() || platform::is_share_root(current))
        {
            break;
        }
    }

    return false;
}

fs::path authorize_destination(const fs::path &base, const fs::path &root, std::string_view configured)
{
    if (configured.empty() || configured.find('\\') != std::string_view::npos ||
        configured.starts_with("//?/") || configured.starts_with("//./"))
    {
        throw std::invalid_argument("Use a plain artifact directory path with forward slashes");
    }

    const auto path = from_utf8(configured);
    if (path.has_root_path() && !path.is_absolute())
    {
        throw std::invalid_argument(
            "Artifact destination must be relative to the definition or fully absolute");
    }

    for (const auto &component : path.relative_path())
    {
        validate_path_component(platform::generic_path_utf8(component));
    }

    const auto destination = (base / path).make_preferred();
    const auto anchor = root.lexically_normal().make_preferred();
    if (!contains_path(anchor, destination))
    {
        throw std::invalid_argument("Artifact destination is outside the allowed root: " +
                                    platform::generic_path_utf8(destination));
    }

    return destination;
}

fs::path resolve_destination(const fs::path &base, const fs::path &root, std::string_view configured)
{
    const auto destination = authorize_destination(base, root, configured);
    const auto anchor = root.lexically_normal().make_preferred();
    check_artifact_directories(anchor, true);
    check_artifact_directories(destination, false);
    auto resolved = fs::weakly_canonical(destination).make_preferred();
    const auto canonical_anchor = fs::canonical(anchor).make_preferred();
    if (std::ranges::mismatch(canonical_anchor, resolved).in1 != canonical_anchor.end())
    {
        throw std::invalid_argument("Resolved artifact destination is outside the allowed root: " +
                                    platform::generic_path_utf8(resolved));
    }

    return resolved;
}

} // namespace dh::artifacts
