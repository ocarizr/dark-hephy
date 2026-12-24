#include "store_windows.hpp"
#include <artifacts/contracts/file_readback.hpp>
#include <artifacts/contracts/publication_receipts.hpp>
#include <limits>
#include <models/json.hpp>
#include <platform_contracts/legacy/paths.hpp>
#include <platform_contracts/windows_files.hpp>
#include <result/throwing_boundary.hpp>

namespace dh::artifacts::directory_detail
{
using namespace platform::windows_files;
using platform::generic_path_utf8;
using platform::inspect_path;
using platform::PathKind;

void remove_orphan(const fs::path &path)
{
    const auto kind = dh::legacy::value_or_throw(inspect_path(path));
    if (kind == PathKind::Missing)
    {
        return;
    }

    if (kind != PathKind::Directory)
    {
        throw std::runtime_error("Unexpected entry in private staging: " + generic_path_utf8(path));
    }

    for (const auto &entry : fs::recursive_directory_iterator(path))
    {
        dh::legacy::value_or_throw(inspect_path(entry.path()));
    }

    fs::remove_all(path);
}

void recover_staging(const fs::path &staging)
{
    const auto marker = staging / staging_marker;
    if (dh::legacy::value_or_throw(inspect_path(marker)) == PathKind::Missing)
    {
        if (!fs::is_empty(staging))
        {
            throw std::runtime_error("Unowned private artifact staging: " + generic_path_utf8(staging));
        }

        const auto owner = dh::legacy::value_or_throw(File::open(marker, GENERIC_WRITE, 0, CREATE_NEW));
        dh::legacy::value_or_throw(flush_file(owner, marker));
        return;
    }

    if (measure(marker).bytes != 0)
    {
        throw std::runtime_error("Conflicting private artifact staging marker: " + generic_path_utf8(marker));
    }

    // The store lock is the lease for every in-flight staging directory. A
    // later holder can clean abandoned work even if the next cook changed keys.
    std::vector<fs::path> orphans;
    for (const auto &entry : fs::directory_iterator(staging))
    {
        if (entry.path() == marker)
        {
            continue;
        }

        const auto name = generic_path_utf8(entry.path().filename());
        if (!is_digest(name) || dh::legacy::value_or_throw(inspect_path(entry.path())) != PathKind::Directory)
        {
            throw std::runtime_error("Conflicting entry in private artifact staging: " +
                                     generic_path_utf8(entry.path()));
        }

        orphans.push_back(entry.path());
    }

    for (const auto &path : orphans)
    {
        remove_orphan(path);
    }
}

void probe_rename(const fs::path &workspace)
{
    const auto from = workspace / "a";
    const auto to = workspace / "b";
    fs::create_directory(from);
    fs::create_directory(to);
    const auto collision =
        platform::move_file(platform::native_path_for_io(from), platform::native_path_for_io(to), false);
    if (!collision)
    {
        throw std::runtime_error("Destination overwrote an existing directory during the commit probe");
    }

    const auto error = static_cast<unsigned long>(collision.value());
    if ((error != ERROR_ALREADY_EXISTS && error != ERROR_FILE_EXISTS && error != ERROR_ACCESS_DENIED) ||
        !fs::remove(to))
    {
        windows_error("Artifact commit collision probe failed", to, error);
    }

    dh::legacy::value_or_throw(rename_exclusive(from, to));
    if (dh::legacy::value_or_throw(inspect_path(from)) != PathKind::Missing ||
        dh::legacy::value_or_throw(inspect_path(to)) != PathKind::Directory)
    {
        throw std::runtime_error("Destination did not expose the expected atomic rename");
    }

    fs::remove(to);
}

void rename_replace(const fs::path &from, const fs::path &to)
{
    if (const auto error =
            platform::move_file(platform::native_path_for_io(from), platform::native_path_for_io(to), true))
    {
        throw fs::filesystem_error("Atomic latest update failed", to, error);
    }
}

void probe_replace(const fs::path &work)
{
    const auto from = work / "replace-from";
    const auto to = work / "replace-to";
    dh::legacy::value_or_throw(write_document(from, "new"));
    dh::legacy::value_or_throw(write_document(to, "old"));
    rename_replace(from, to);
    if (dh::legacy::value_or_throw(inspect_path(from)) != PathKind::Missing ||
        dh::legacy::value_or_throw(read_document(to, 3)) != "new")
    {
        throw std::runtime_error("Destination did not expose the expected latest replacement");
    }

    fs::remove(to);
}

std::string latest_record(std::string_view key)
{
    return "{\"schema\":1,\"key\":" + dh::json_string(key) + ",\"receipt\":" +
           dh::json_string(std::string(builds_directory) + '/' + std::string(key) + '/' +
                           std::string(receipt_filename)) +
           "}\n";
}

std::string read_latest(const fs::path &root)
{
    const auto path = root / latest_filename;
    if (dh::legacy::value_or_throw(inspect_path(path)) == PathKind::Missing)
    {
        return {};
    }

    constexpr std::string_view prefix = "{\"schema\":1,\"key\":\"";
    const auto text = dh::legacy::value_or_throw(read_document(path, latest_record_limit));
    const auto key = std::string_view(text).substr(std::min(prefix.size(), text.size()), sha256_text_length);
    if (!is_digest(key) || latest_record(key) != text)
    {
        throw std::runtime_error("Conflicting artifact latest pointer");
    }

    const auto build = root / builds_directory / key;
    check_artifact_directories(build, true);
    const auto receipt = dh::legacy::value_or_throw(
        File::open(build / receipt_filename, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING));
    return text;
}

void advance_latest(const fs::path &work, const fs::path &root, const std::string &key)
{
    const auto pending = work / latest_filename;
    const auto latest = root / latest_filename;
    const auto text = latest_record(key);
    dh::legacy::value_or_throw(write_document(pending, text));
    try
    {
        rename_replace(pending, latest);
    }
    catch (const fs::filesystem_error &)
    {
        // A lost SMB response can follow a successful server-side rename.
        if (read_latest(root) != text)
        {
            throw;
        }
    }
}

} // namespace dh::artifacts::directory_detail
