#include "store_windows.hpp"
#include <artifacts/contracts/file_readback.hpp>
#include <artifacts/contracts/publication_receipts.hpp>
#include <models/json.hpp>
#include <platform_contracts/windows_files.hpp>

namespace dh::artifacts::directory_detail
{
using namespace platform::windows_files;
using platform::generic_path_to_utf8;
using platform::inspect_path;
using platform::PathKind;

Result<void> visit_directory(const fs::path &directory,
                             const std::function<Result<void>(const fs::path &)> &visit)
{
    std::error_code status;
    const fs::directory_iterator end;
    for (fs::directory_iterator entry(directory, status); entry != end && !status; entry.increment(status))
    {
        auto visited = visit(entry->path());
        if (!visited)
        {
            return visited;
        }
    }

    if (status)
    {
        return Result<void>::failure(path_error(ErrorCode::IoFailure, status.message(), directory));
    }

    return Result<void>::success();
}

Result<void> commit_directory(const fs::path &from, const fs::path &to)
{
    auto renamed = rename_exclusive(from, to);
    if (renamed)
    {
        return renamed;
    }

    // A failed rename can follow a server-side commit. The caller pins and
    // verifies the resulting directory before accepting it.
    auto kind = inspect_path(to);
    if (kind && *kind.value_if() == PathKind::Directory)
    {
        return Result<void>::success();
    }

    return renamed;
}

Result<PublicationLocation> locate_receipt(const std::string &key, const fs::path &directory)
{
    auto reference = generic_path_to_utf8(directory / receipt_filename);
    if (auto *error = reference.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    return Result<PublicationLocation>::success(PublicationLocation{key, std::move(*reference.value_if())});
}

Result<void> prepare_store_directory(const fs::path &directory, DirectoryPins &pins)
{
    auto checked = check_artifact_directories(directory, false);
    if (auto *error = checked.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto created = create_store_directory(directory);
    if (auto *error = created.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return pins.pin(directory);
}

Result<void> create_store_directory(const fs::path &path, std::string_view claim)
{
    std::error_code status;
    const auto created = fs::create_directory(path, status);
    if (status)
    {
        return Result<void>::failure(path_error(ErrorCode::IoFailure, status.message(), path));
    }

    if (!created && !claim.empty())
    {
        return Result<void>::failure(path_error(ErrorCode::IoFailure, claim, path));
    }

    return Result<void>::success();
}

Result<void> remove_orphan(const fs::path &path)
{
    auto kind = inspect_path(path);
    if (auto *error = kind.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*kind.value_if() == PathKind::Missing)
    {
        return Result<void>::success();
    }

    if (*kind.value_if() != PathKind::Directory)
    {
        return Result<void>::failure(
            path_error(ErrorCode::DependencyFailure, "Unexpected entry in private staging", path));
    }

    std::error_code status;
    const fs::recursive_directory_iterator end;
    for (fs::recursive_directory_iterator entry(path, status); entry != end && !status;
         entry.increment(status))
    {
        auto child = inspect_path(entry->path());
        if (auto *error = child.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    if (status)
    {
        return Result<void>::failure(path_error(ErrorCode::IoFailure, status.message(), path));
    }

    fs::remove_all(path, status);
    if (status)
    {
        return Result<void>::failure(path_error(ErrorCode::IoFailure, status.message(), path));
    }

    return Result<void>::success();
}

namespace
{
Result<void> recover_owned_staging(const fs::path &staging, const fs::path &marker)
{
    // The store lock is the lease for every in-flight staging directory. A
    // later holder can clean abandoned work even if the next cook changed keys.
    std::vector<fs::path> orphans;
    std::error_code status;
    const fs::directory_iterator end;
    for (fs::directory_iterator entry(staging, status); entry != end && !status; entry.increment(status))
    {
        if (entry->path() == marker)
        {
            continue;
        }

        auto name = generic_path_to_utf8(entry->path().filename());
        if (auto *error = name.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (is_digest(*name.value_if()))
        {
            auto child = inspect_path(entry->path());
            if (auto *error = child.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            if (*child.value_if() == PathKind::Directory)
            {
                orphans.push_back(entry->path());
                continue;
            }
        }

        return Result<void>::failure(path_error(
            ErrorCode::DependencyFailure, "Conflicting entry in private artifact staging", entry->path()));
    }

    if (status)
    {
        return Result<void>::failure(path_error(ErrorCode::IoFailure, status.message(), staging));
    }

    for (const auto &path : orphans)
    {
        auto removed = remove_orphan(path);
        if (!removed)
        {
            return removed;
        }
    }

    return Result<void>::success();
}

} // namespace

Result<void> recover_staging(const fs::path &staging)
{
    const auto marker = staging / staging_marker;
    auto kind = inspect_path(marker);
    if (auto *error = kind.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    std::error_code status;
    if (*kind.value_if() == PathKind::Missing)
    {
        const auto empty = fs::is_empty(staging, status);
        if (status)
        {
            return Result<void>::failure(path_error(ErrorCode::IoFailure, status.message(), staging));
        }

        if (!empty)
        {
            return Result<void>::failure(
                path_error(ErrorCode::DependencyFailure, "Unowned private artifact staging", staging));
        }

        auto owner = File::open(marker, GENERIC_WRITE, 0, CREATE_NEW);
        if (auto *error = owner.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        return flush_file(*owner.value_if(), marker);
    }

    auto identity = measure(marker);
    if (auto *error = identity.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (identity.value_if()->bytes != 0)
    {
        return Result<void>::failure(
            path_error(ErrorCode::DependencyFailure, "Conflicting private artifact staging marker", marker));
    }

    return recover_owned_staging(staging, marker);
}

Result<void> probe_rename(const fs::path &workspace)
{
    const auto from = workspace / "a";
    const auto to = workspace / "b";
    auto source = create_store_directory(from);
    if (auto *error = source.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto target = create_store_directory(to);
    if (auto *error = target.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto collision =
        platform::move_file(platform::native_path_for_io(from), platform::native_path_for_io(to), false);
    if (!collision)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Destination overwrote an existing directory during the commit probe"});
    }

    const auto native = static_cast<unsigned long>(collision.value());
    std::error_code status;
    if ((native != ERROR_ALREADY_EXISTS && native != ERROR_FILE_EXISTS && native != ERROR_ACCESS_DENIED) ||
        !fs::remove(to, status))
    {
        return Result<void>::failure(windows_error("Artifact commit collision probe failed", to, native));
    }

    auto renamed = rename_exclusive(from, to);
    if (auto *error = renamed.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto old_kind = inspect_path(from);
    if (auto *error = old_kind.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto new_kind = inspect_path(to);
    if (auto *error = new_kind.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*old_kind.value_if() != PathKind::Missing || *new_kind.value_if() != PathKind::Directory)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Destination did not expose the expected atomic rename"});
    }

    fs::remove(to, status);
    if (status)
    {
        return Result<void>::failure(path_error(ErrorCode::IoFailure, status.message(), to));
    }

    return Result<void>::success();
}

namespace
{
Result<void> rename_replace(const fs::path &from, const fs::path &to)
{
    if (const auto error =
            platform::move_file(platform::native_path_for_io(from), platform::native_path_for_io(to), true))
    {
        return Result<void>::failure(
            path_error(ErrorCode::IoFailure, "Atomic latest update failed: " + error.message(), to));
    }

    return Result<void>::success();
}

std::string latest_record(std::string_view key)
{
    return "{\"schema\":1,\"key\":" + dh::json_string(key) + ",\"receipt\":" +
           dh::json_string(std::string(builds_directory) + '/' + std::string(key) + '/' +
                           std::string(receipt_filename)) +
           "}\n";
}
} // namespace

Result<void> probe_replace(const fs::path &work)
{
    const auto from = work / "replace-from";
    const auto to = work / "replace-to";
    auto source = write_document(from, "new");
    if (auto *error = source.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto target = write_document(to, "old");
    if (auto *error = target.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto renamed = rename_replace(from, to);
    if (auto *error = renamed.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto old_kind = inspect_path(from);
    if (auto *error = old_kind.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    constexpr auto failed = "Destination did not expose the expected latest replacement";
    if (*old_kind.value_if() != PathKind::Missing)
    {
        return Result<void>::failure({ErrorCode::IoFailure, failed});
    }

    auto content = read_document(to, 3);
    if (auto *error = content.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*content.value_if() != "new")
    {
        return Result<void>::failure({ErrorCode::IoFailure, failed});
    }

    std::error_code status;
    fs::remove(to, status);
    if (status)
    {
        return Result<void>::failure(path_error(ErrorCode::IoFailure, status.message(), to));
    }

    return Result<void>::success();
}

Result<std::string> read_latest(const fs::path &root)
{
    const auto path = root / latest_filename;
    auto kind = inspect_path(path);
    if (auto *error = kind.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    if (*kind.value_if() == PathKind::Missing)
    {
        return Result<std::string>::success();
    }

    constexpr std::string_view prefix = "{\"schema\":1,\"key\":\"";
    auto text = read_document(path, latest_record_limit);
    if (!text)
    {
        return text;
    }

    const auto &body = *text.value_if();
    const auto key = std::string_view(body).substr(std::min(prefix.size(), body.size()), sha256_text_length);
    if (!is_digest(key) || latest_record(key) != body)
    {
        return Result<std::string>::failure(
            {ErrorCode::DependencyFailure, "Conflicting artifact latest pointer"});
    }

    const auto build = root / builds_directory / key;
    auto ready = check_artifact_directories(build, true);
    if (auto *error = ready.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto receipt = File::open(build / receipt_filename, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING);
    if (auto *error = receipt.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    return text;
}

Result<void> advance_latest(const fs::path &work, const fs::path &root, const std::string &key)
{
    const auto pending = work / latest_filename;
    const auto latest = root / latest_filename;
    const auto text = latest_record(key);
    auto written = write_document(pending, text);
    if (auto *error = written.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto renamed = rename_replace(pending, latest);
    if (renamed)
    {
        return renamed;
    }

    // A lost SMB response can follow a successful server-side rename.
    auto observed = read_latest(root);
    if (observed && *observed.value_if() == text)
    {
        return Result<void>::success();
    }

    return renamed;
}

} // namespace dh::artifacts::directory_detail
