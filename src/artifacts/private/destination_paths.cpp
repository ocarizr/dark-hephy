#include <algorithm>
#include <artifacts/contracts/file_readback.hpp>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/publication_paths.hpp>

namespace fs = std::filesystem;

namespace dh::artifacts
{
namespace
{
Result<void> validate_component(const fs::path &component)
{
    auto name = platform::generic_path_to_utf8(component);
    if (auto *error = name.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return validate_path_component(*name.value_if());
}

Error destination_error(ErrorCode code, std::string message, const fs::path &path)
{
    auto name = platform::generic_path_to_utf8(path);
    if (name)
    {
        message += ": " + *name.value_if();
    }

    return {code, std::move(message)};
}

bool path_is_missing(const std::error_code &status)
{
    return status == std::errc::no_such_file_or_directory || status == std::errc::not_a_directory;
}

Error path_identity_error(const std::error_code &status)
{
    return {ErrorCode::IoFailure, "Cannot compare artifact path identity: " + status.message()};
}

Result<bool> path_resolves(const fs::path &path)
{
    std::error_code status;
    const auto kind = fs::status(path, status);
    if (status && !path_is_missing(status))
    {
        return Result<bool>::failure(path_identity_error(status));
    }

    return Result<bool>::success(!status && kind.type() != fs::file_type::not_found);
}

Result<bool> compare_path_identity(const fs::path &left, const fs::path &right)
{
    std::error_code status;
    const bool equivalent = fs::equivalent(left, right, status);
    if (!status || path_is_missing(status))
    {
        return Result<bool>::success(equivalent);
    }

    // libc++ can report this error whenever it cannot resolve either operand.
    // Probe both paths to distinguish absence from filesystem errors.
    if (status == std::errc::operation_not_supported)
    {
        auto left_resolves = path_resolves(left);
        if (!left_resolves)
        {
            return left_resolves;
        }

        auto right_resolves = path_resolves(right);
        if (!right_resolves)
        {
            return right_resolves;
        }

        if (!*left_resolves.value_if() || !*right_resolves.value_if())
        {
            return Result<bool>::success(false);
        }
    }

    return Result<bool>::failure(path_identity_error(status));
}
} // namespace

Result<void> check_artifact_directories(const fs::path &path, bool must_exist)
{
    auto current = path.root_path();
    for (const auto &component : path.relative_path())
    {
        auto valid = validate_component(component);
        if (!valid)
        {
            return valid;
        }

        current /= component;
        // GetFileAttributes does not handle bare UNC share roots.
        if (platform::is_share_root(current))
        {
            continue;
        }

        auto kind = platform::inspect_path(current);
        if (auto *error = kind.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (*kind.value_if() == platform::PathKind::File ||
            (must_exist && *kind.value_if() != platform::PathKind::Directory))
        {
            return Result<void>::failure(
                destination_error(ErrorCode::InvalidInput, "Expected an artifact directory", current));
        }
    }

    return Result<void>::success();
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

Result<bool> contains_physical_path(const fs::path &root, const fs::path &candidate)
{
    if (contains_path(root, candidate))
    {
        return Result<bool>::success(true);
    }

    // Compare existing ancestors as filesystem objects. Drive letters, UNC spellings
    // and Windows short names may refer to a directory with a different lexical path.
    for (auto current = candidate; !current.empty(); current = current.parent_path())
    {
        auto equivalent = compare_path_identity(root, current);
        if (!equivalent || *equivalent.value_if())
        {
            return equivalent;
        }

        if (current == current.root_path() || platform::is_share_root(current))
        {
            break;
        }
    }

    return Result<bool>::success(false);
}

Result<fs::path> authorize_destination(const fs::path &base, const fs::path &root,
                                       std::string_view configured)
{
    if (configured.empty() || configured.find('\\') != std::string_view::npos ||
        configured.starts_with("//?/") || configured.starts_with("//./"))
    {
        return Result<fs::path>::failure(
            {ErrorCode::InvalidInput, "Use a plain artifact directory path with forward slashes"});
    }

    auto decoded = platform::path_from_utf8(configured);
    if (!decoded)
    {
        return decoded;
    }

    const auto &path = *decoded.value_if();
    if (path.has_root_path() && !path.is_absolute())
    {
        return Result<fs::path>::failure(
            {ErrorCode::InvalidInput,
             "Artifact destination must be relative to the definition or fully absolute"});
    }

    for (const auto &component : path.relative_path())
    {
        auto valid = validate_component(component);
        if (auto *error = valid.error_if())
        {
            return Result<fs::path>::failure(std::move(*error));
        }
    }

    auto destination = (base / path).make_preferred();
    const auto anchor = root.lexically_normal().make_preferred();
    if (!contains_path(anchor, destination))
    {
        return Result<fs::path>::failure(destination_error(
            ErrorCode::InvalidInput, "Artifact destination is outside the allowed root", destination));
    }

    return Result<fs::path>::success(std::move(destination));
}

Result<fs::path> resolve_destination(const fs::path &base, const fs::path &root, std::string_view configured)
{
    auto authorized = authorize_destination(base, root, configured);
    if (!authorized)
    {
        return authorized;
    }

    const auto &destination = *authorized.value_if();
    const auto anchor = root.lexically_normal().make_preferred();
    auto checked = check_artifact_directories(anchor, true);
    if (auto *error = checked.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    auto ready = check_artifact_directories(destination, false);
    if (auto *error = ready.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    std::error_code status;
    auto resolved = fs::weakly_canonical(destination, status).make_preferred();
    if (status)
    {
        return Result<fs::path>::failure(destination_error(
            ErrorCode::IoFailure, "Cannot resolve artifact destination: " + status.message(), destination));
    }

    const auto canonical_anchor = fs::canonical(anchor, status).make_preferred();
    if (status)
    {
        return Result<fs::path>::failure(destination_error(
            ErrorCode::IoFailure, "Cannot resolve allowed artifact root: " + status.message(), anchor));
    }

    if (std::ranges::mismatch(canonical_anchor, resolved).in1 != canonical_anchor.end())
    {
        return Result<fs::path>::failure(destination_error(
            ErrorCode::InvalidInput, "Resolved artifact destination is outside the allowed root", resolved));
    }

    return Result<fs::path>::success(std::move(resolved));
}
} // namespace dh::artifacts
