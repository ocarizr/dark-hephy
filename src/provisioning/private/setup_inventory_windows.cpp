#define NOMINMAX
#include "setup_staging_windows.hpp"
#include <algorithm>
#include <artifacts/publication_compatibility.hpp>
#include <chrono>
#include <environment/dependency_inspection.hpp>
#include <fstream>
#include <platform_contracts/effects.hpp>
#include <platform_contracts/paths.hpp>
#include <thread>
#include <utility>
#include <vector>
#include <windows.h>

namespace dh::provisioning
{
namespace fs = std::filesystem;
using namespace detail;

namespace
{
constexpr size_t max_entries = 100'000;

Result<void> reject_streams(const fs::path &path)
{
    WIN32_FIND_STREAM_DATA stream{};
    const auto search = FindFirstStreamW(path.c_str(), FindStreamInfoStandard, &stream, 0);
    if (search == INVALID_HANDLE_VALUE)
    {
        const auto error = GetLastError();
        if (error != ERROR_HANDLE_EOF)
        {
            return Result<void>::failure(
                windows_error("Cannot inspect provisioning data streams", path, error));
        }

        return Result<void>::success();
    }

    bool named = std::wstring_view(stream.cStreamName) != L"::$DATA";
    while (!named && FindNextStreamW(search, &stream))
    {
        named = std::wstring_view(stream.cStreamName) != L"::$DATA";
    }

    const auto error = GetLastError();
    FindClose(search);
    if (named)
    {
        return Result<void>::failure({error_code(Failure::Integrity), "Named data streams are unsupported"});
    }

    if (error != ERROR_HANDLE_EOF)
    {
        return Result<void>::failure(windows_error("Cannot inspect provisioning data streams", path, error));
    }

    return Result<void>::success();
}

Result<void> flush_output(const fs::path &path)
{
    Handle file(CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                            FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    if (file.get() == INVALID_HANDLE_VALUE || !FlushFileBuffers(file.get()))
    {
        return Result<void>::failure(windows_error("Cannot flush prepared dependency file", path));
    }

    return Result<void>::success();
}

bool receipt_name(const fs::path &name)
{
    return artifacts::contains_path(fs::path(detail::receipt_filename), name);
}

using Tree = std::map<fs::path, std::optional<artifacts::FileEvidence>>;

struct TreeEntry
{
    bool receipt;
    std::optional<artifacts::FileEvidence> evidence;
};

Result<bool> payload_directory(const fs::path &path, const fs::path &relative)
{
    const auto attributes = GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES)
    {
        return Result<bool>::failure(windows_error("Unsafe entry in provisioning payload", path));
    }

    if (attributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE))
    {
        auto name = platform::path_to_utf8(relative);
        return Result<bool>::failure(
            {ErrorCode::DependencyFailure, name ? "Unsafe entry in provisioning payload: " + *name.value_if()
                                                : "Unsafe entry in provisioning payload"});
    }

    return Result<bool>::success((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0);
}

Result<TreeEntry> inspect_entry(const fs::directory_entry &entry, const fs::path &relative, bool installed,
                                const fs::path &copy_to, bool flush, const Cancellation &stop)
{
    auto component_result = detail::validate_payload_component(entry.path().filename());
    if (auto *error = component_result.error_if())
    {
        return Result<TreeEntry>::failure(std::move(*error));
    }

    auto directory_result = payload_directory(entry.path(), relative);
    if (auto *error = directory_result.error_if())
    {
        return Result<TreeEntry>::failure(std::move(*error));
    }

    const auto &directory = *directory_result.value_if();
    auto streams_result = reject_streams(entry.path());
    if (auto *error = streams_result.error_if())
    {
        return Result<TreeEntry>::failure(std::move(*error));
    }

    if (receipt_name(relative))
    {
        if (installed && relative == detail::receipt_filename && !directory)
        {
            return Result<TreeEntry>::success(TreeEntry{true, {}});
        }

        return Result<TreeEntry>::failure(
            {ErrorCode::DependencyFailure, "Reserved provisioning receipt path in payload"});
    }

    if (directory)
    {
        if (!copy_to.empty())
        {
            std::error_code status;
            if (!fs::create_directory(copy_to / relative, status))
            {
                return Result<TreeEntry>::failure(
                    detail::staging_error("Conflicting staged directory", relative, status));
            }
        }

        return Result<TreeEntry>::success(TreeEntry{false, {}});
    }

    auto evidence_result =
        detail::verified_file(entry.path(), stop, copy_to.empty() ? fs::path{} : copy_to / relative);
    if (auto *error = evidence_result.error_if())
    {
        return Result<TreeEntry>::failure(std::move(*error));
    }

    if (flush)
    {
        auto flushed_result = flush_output(entry.path());
        if (auto *error = flushed_result.error_if())
        {
            return Result<TreeEntry>::failure(std::move(*error));
        }
    }

    return Result<TreeEntry>::success(TreeEntry{false, std::move(*evidence_result.value_if())});
}

Result<Tree> inspect_tree(const fs::path &directory, bool installed, const Cancellation &stop,
                          const fs::path &copy_to = {}, bool flush = false, size_t limit = max_entries)
{
    DirectoryPins pins;
    auto pinned_result = pins.pin(directory);
    if (auto *error = pinned_result.error_if())
    {
        return Result<Tree>::failure(std::move(*error));
    }

    auto streams_result = reject_streams(directory);
    if (auto *error = streams_result.error_if())
    {
        return Result<Tree>::failure(std::move(*error));
    }

    Tree entries;
    std::error_code status;
    for (fs::recursive_directory_iterator it(directory, status), end; !status && it != end;
         it.increment(status))
    {
        auto active_result = detail::check_cancellation(stop);
        if (auto *error = active_result.error_if())
        {
            return Result<Tree>::failure(std::move(*error));
        }

        if (entries.size() == limit)
        {
            return Result<Tree>::failure(
                {ErrorCode::DependencyFailure, "Provisioning payload exceeds the file count limit"});
        }

        const auto relative = it->path().lexically_relative(directory);
        auto entry_result = inspect_entry(*it, relative, installed, copy_to, flush, stop);
        if (auto *error = entry_result.error_if())
        {
            return Result<Tree>::failure(std::move(*error));
        }

        const auto &data = *entry_result.value_if();
        if (!data.receipt)
        {
            entries.emplace(relative, std::move(entry_result.value_if()->evidence));
        }
    }

    if (status)
    {
        return Result<Tree>::failure(
            detail::staging_error("Cannot enumerate provisioning payload", directory, status));
    }

    return Result<Tree>::success(std::move(entries));
}

} // namespace

Result<void> detail::stage_directory(const fs::path &source, const fs::path &installation,
                                     const Cancellation &stop)
{
    auto staged_result = inspect_tree(source, false, stop, installation);
    if (auto *error = staged_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::success();
}

Result<std::string> detail::inventory(const fs::path &directory, bool installed, const Cancellation &stop,
                                      bool flush)
{
    std::string tree;
    auto entries_result = inspect_tree(directory, installed, stop, {}, flush);
    if (auto *error = entries_result.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    const auto &entries = *entries_result.value_if();
    for (const auto &[path, evidence] : entries)
    {
        auto name_result = platform::path_to_utf8(path);
        if (auto *error = name_result.error_if())
        {
            return Result<std::string>::failure(std::move(*error));
        }

        const auto &name = *name_result.value_if();
        tree += artifacts::json_string(name) + ' ';
        if (evidence)
        {
            tree += std::to_string(evidence->bytes) + ' ' + evidence->sha256;
        }

        tree += '\n';
    }

    return Result<std::string>::success(std::move(tree));
}

Result<std::string> detail::machine_layout_identity(const fs::path &directory, const Cancellation &stop)
{
    constexpr size_t max_machine_layout_entries = 8192;
    std::map<std::string, std::string> entries;
    auto inventory_result = inspect_tree(directory, false, stop, {}, false, max_machine_layout_entries);
    if (auto *error = inventory_result.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    const auto &inventory = *inventory_result.value_if();
    for (const auto &[path, evidence] : inventory)
    {
        auto name_result = platform::path_to_utf8(path);
        if (auto *error = name_result.error_if())
        {
            return Result<std::string>::failure(std::move(*error));
        }

        auto portable = std::move(*name_result.value_if());
        std::ranges::replace(portable, '\\', '/');
        entries.emplace(std::move(portable),
                        evidence ? std::to_string(evidence->bytes) + ' ' + evidence->sha256 : "");
    }

    std::string tree;
    for (const auto &[path, contents] : entries)
    {
        tree += artifacts::json_string(path) + ' ' + contents + '\n';
    }

    return inventory_digest(tree);
}

} // namespace dh::provisioning
