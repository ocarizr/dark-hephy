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
constexpr auto control_prefix = L".darkhephy-prepare-";
constexpr auto owner_directory = ".owner-v1";
constexpr auto lock_timeout = std::chrono::minutes(5);
constexpr auto lock_poll = std::chrono::milliseconds(50);

Result<Handle> acquire(const fs::path &path, const Cancellation &stop)
{
    const auto deadline = platform::MonotonicClock::now() + lock_timeout;
    for (;;)
    {
        auto active_result = detail::check_cancellation(stop);
        if (auto *error = active_result.error_if())
        {
            return Result<Handle>::failure(std::move(*error));
        }

        Handle handle(CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                                  FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
        if (handle.get() != INVALID_HANDLE_VALUE)
        {
            BY_HANDLE_FILE_INFORMATION info{};
            if (!GetFileInformationByHandle(handle.get(), &info) ||
                GetFileType(handle.get()) != FILE_TYPE_DISK || info.nNumberOfLinks != 1 ||
                (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
            {
                return Result<Handle>::failure({error_code(Failure::Conflict), "Unsafe provisioning lock"});
            }

            return Result<Handle>::success(std::move(handle));
        }

        const auto error = GetLastError();
        if (error != ERROR_SHARING_VIOLATION && error != ERROR_LOCK_VIOLATION)
        {
            return Result<Handle>::failure(windows_error("Cannot open provisioning lock", path, error));
        }

        if (platform::MonotonicClock::now() >= deadline)
        {
            return Result<Handle>::failure(
                {error_code(Failure::Conflict), "Timed out waiting for provisioning lock"});
        }

        std::this_thread::sleep_for(lock_poll);
    }
}

Result<void> write_record(const fs::path &path, std::string_view record)
{
    Handle file(CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_FLAG_OPEN_REPARSE_POINT,
                            nullptr));
    if (file.get() == INVALID_HANDLE_VALUE)
    {
        return Result<void>::failure(windows_error("Cannot create provisioning record", path));
    }

    DWORD written{};
    const auto bytes = static_cast<DWORD>(record.size());
    if (!WriteFile(file.get(), record.data(), bytes, &written, nullptr) || written != bytes ||
        !FlushFileBuffers(file.get()))
    {
        return Result<void>::failure(windows_error("Cannot flush provisioning record", path));
    }

    return Result<void>::success();
}

Result<bool> matches_record(const fs::path &path, std::string_view expected)
{
    auto present_result = detail::exists(path);
    if (auto *error = present_result.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto &present = *present_result.value_if();

    if (!present)
    {
        return Result<bool>::success(false);
    }

    auto evidence_result = detail::verified_file(path, {});
    if (auto *error = evidence_result.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto &evidence = *evidence_result.value_if();
    auto digest_result = detail::inventory_digest(expected);
    if (auto *error = digest_result.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto &digest = *digest_result.value_if();

    return Result<bool>::success(evidence.bytes == expected.size() && evidence.sha256 == digest);
}

// Reparse points are removed as leaves. Never traverse them while reclaiming installer output.
Result<void> remove_private(const fs::path &path)
{
    const auto attributes = GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES)
    {
        return Result<void>::failure(windows_error("Cannot inspect private provisioning data", path));
    }

    if ((attributes & FILE_ATTRIBUTE_DIRECTORY) && !(attributes & FILE_ATTRIBUTE_REPARSE_POINT))
    {
        std::error_code status;
        for (fs::directory_iterator it(path, status), end; !status && it != end; it.increment(status))
        {
            auto removed_result = remove_private(it->path());
            if (auto *error = removed_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }

        if (status)
        {
            return Result<void>::failure(
                detail::staging_error("Cannot enumerate private provisioning data", path, status));
        }
    }

    Handle entry(CreateFileW(path.c_str(), DELETE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                             nullptr, OPEN_EXISTING,
                             FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr));
    FILE_DISPOSITION_INFO_EX disposition{FILE_DISPOSITION_FLAG_DELETE |
                                         FILE_DISPOSITION_FLAG_POSIX_SEMANTICS |
                                         FILE_DISPOSITION_FLAG_IGNORE_READONLY_ATTRIBUTE};
    if (entry.get() == INVALID_HANDLE_VALUE ||
        !SetFileInformationByHandle(entry.get(), FileDispositionInfoEx, &disposition, sizeof disposition))
    {
        return Result<void>::failure(windows_error("Cannot remove private provisioning data", path));
    }

    return Result<void>::success();
}

Result<void> recognize_workspace(const fs::path &workspace, const fs::path &owner)
{
    const auto check_directory = [](const fs::path &path) {
        const auto attrs = GetFileAttributesW(path.c_str());
        return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) &&
               !(attrs & FILE_ATTRIBUTE_REPARSE_POINT);
    };
    const auto invalid = [] {
        return Result<void>::failure(
            {ErrorCode::InvalidState, "Inspect unrecognized provisioning workspace"});
    };
    if (!check_directory(workspace))
    {
        return invalid();
    }

    std::error_code status;
    const auto empty = fs::is_empty(workspace, status);
    if (status)
    {
        return Result<void>::failure(
            detail::staging_error("Cannot inspect provisioning workspace", workspace, status));
    }

    if (!empty && (!check_directory(owner) || !fs::is_empty(owner, status)))
    {
        if (status)
        {
            return Result<void>::failure(
                detail::staging_error("Cannot inspect workspace owner marker", owner, status));
        }

        return invalid();
    }

    return Result<void>::success();
}

Result<void> reclaim_workspace(const fs::path &workspace)
{
    auto present_result = detail::exists(workspace);
    if (auto *error = present_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &present = *present_result.value_if();

    if (!present)
    {
        return Result<void>::success();
    }

    const auto owner = workspace / owner_directory;
    auto recognized_result = recognize_workspace(workspace, owner);
    if (auto *error = recognized_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    std::error_code status;
    for (fs::directory_iterator it(workspace, status), end; !status && it != end; it.increment(status))
    {
        if (it->path() != owner)
        {
            auto removed_result = remove_private(it->path());
            if (auto *error = removed_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
    }

    if (status)
    {
        return Result<void>::failure(
            detail::staging_error("Cannot enumerate provisioning workspace", workspace, status));
    }

    // Remove the owner marker last so interrupted reclamation can be retried.
    auto owned_result = detail::exists(owner);
    if (auto *error = owned_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &owned = *owned_result.value_if();

    if (owned)
    {
        auto removed_result = remove_private(owner);
        if (auto *error = removed_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    return remove_private(workspace);
}

Result<void> start_workspace(const fs::path &workspace)
{
    auto reclaimed_result = reclaim_workspace(workspace);
    if (auto *error = reclaimed_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    std::error_code status;
    if (!fs::create_directory(workspace, status) ||
        !fs::create_directory(workspace / owner_directory, status))
    {
        if (status)
        {
            return Result<void>::failure(
                detail::staging_error("Cannot reserve a private provisioning workspace", workspace, status));
        }

        return Result<void>::failure(
            {ErrorCode::InvalidState, "Cannot reserve a private provisioning workspace"});
    }

    return Result<void>::success();
}

Result<Outcome> committed_outcome(const fs::path &workspace, Outcome outcome)
{
    auto cleanup = reclaim_workspace(workspace);
    if (!cleanup)
    {
        // The receipt is committed. Keep the workspace for later inspection or reclamation.
        return Result<Outcome>::success(outcome);
    }

    return Result<Outcome>::success(outcome);
}

Result<std::string> receipt(const Action &action, std::string_view tree)
{
    auto kind = environment::kind_name(action.id.kind);
    if (auto *error = kind.error_if())
    {
        return Result<std::string>::failure({ErrorCode::DependencyFailure, std::move(error->message)});
    }

    auto digest_result = detail::inventory_digest(tree);
    if (auto *error = digest_result.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    const auto &digest = *digest_result.value_if();

    return Result<std::string>::success(std::string(action_name(action.provider)) + '\n' +
                                        std::string(*kind.value_if()) + '\n' + action.id.name + '\n' +
                                        environment::version_text(action.version) + '\n' + action.identity +
                                        '\n' + digest + '\n');
}

Result<void> verify(const Action &action, const fs::path &path)
{
    auto observation = observe_custom_installation(path, action.id.kind);
    if (auto *error = observation.error_if())
    {
        return Result<void>::failure(
            {ErrorCode::DependencyFailure,
             "Prepared dependency failed exact-version inspection. " + std::move(error->message)});
    }

    const auto &observed = *observation.value_if();
    if (observed.state != environment::ObservationState::present || observed.version != action.version)
    {
        return Result<void>::failure(
            {ErrorCode::DependencyFailure,
             "Prepared dependency failed exact-version inspection. " + observed.detail});
    }

    return Result<void>::success();
}

Result<void> materialize(const Action &action, const fs::path &workspace, const fs::path &installation,
                         const Cancellation &stop)
{
    if (action.provider == Provider::StagedDirectory)
    {
        return detail::stage_directory(action.source, installation, stop);
    }

    const auto file = workspace / (executes_payload(action.provider) ? "installer.exe" : "archive.tar");
    DirectoryPins pins;
    auto pinned_result = pins.pin(action.source.parent_path());
    if (auto *error = pinned_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto copied_result = detail::verified_file(action.source, stop, file);
    if (auto *error = copied_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &copied = *copied_result.value_if();

    if (copied.sha256 != action.identity)
    {
        return Result<void>::failure(
            {ErrorCode::DependencyFailure, "The operator payload changed before it could be staged"});
    }

    if (executes_payload(action.provider))
    {
        return detail::run_installer(file, installation.parent_path(), installation, stop);
    }

    auto scanned = detail::scan_archive(file, installation, stop);
    if (auto *error = scanned.error_if())
    {
        if (error->code != ErrorCode::Cancelled && error->code != ErrorCode::DependencyFailure)
        {
            error->code = ErrorCode::Unavailable;
        }
    }

    return scanned;
}
} // namespace

Result<void> detail::require_local_ntfs(const fs::path &root)
{
    const auto drive = root.root_path();
    wchar_t format[16]{};
    if (GetDriveTypeW(drive.c_str()) != DRIVE_FIXED ||
        !GetVolumeInformationW(drive.c_str(), nullptr, 0, nullptr, nullptr, nullptr, format,
                               static_cast<unsigned long>(std::size(format))) ||
        std::wstring_view(format) != L"NTFS")
    {
        return Result<void>::failure({ErrorCode::Unavailable, "Use a local fixed NTFS dependency root"});
    }

    return Result<void>::success();
}

static Result<Outcome> reuse_prepared(const Action &action, const fs::path &workspace,
                                      const Cancellation &stop)
{
    auto tree_result = detail::inventory(action.destination, true, stop);
    if (auto *error = tree_result.error_if())
    {
        return Result<Outcome>::failure(std::move(*error));
    }

    const auto &tree = *tree_result.value_if();
    auto record_result = receipt(action, tree);
    if (auto *error = record_result.error_if())
    {
        return Result<Outcome>::failure(std::move(*error));
    }

    const auto &record = *record_result.value_if();
    auto matches_result = matches_record(action.destination / detail::receipt_filename, record);
    if (auto *error = matches_result.error_if())
    {
        return Result<Outcome>::failure(std::move(*error));
    }

    const auto &matches = *matches_result.value_if();

    if (!matches)
    {
        auto path = platform::path_to_utf8(action.destination);
        return Result<Outcome>::failure(
            {ErrorCode::InvalidState,
             path ? "Existing dependency has no matching verified receipt: " + *path.value_if()
                  : "Existing dependency has no matching verified receipt"});
    }

    auto verified_result = verify(action, action.destination);
    if (auto *error = verified_result.error_if())
    {
        return Result<Outcome>::failure(std::move(*error));
    }

    return committed_outcome(workspace, Outcome::Reused);
}

static Result<void> verify_staging(const Action &action, const fs::path &staged, const Cancellation &stop)
{
    auto tree_result = detail::inventory(staged, false, stop, true);
    if (auto *error = tree_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &tree = *tree_result.value_if();

    if (action.provider == Provider::StagedDirectory)
    {
        auto digest_result = detail::inventory_digest(tree);
        if (auto *error = digest_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto &digest = *digest_result.value_if();

        if (digest != action.identity)
        {
            return Result<void>::failure(
                {ErrorCode::DependencyFailure, "The staged dependency contents changed during preparation"});
        }
    }

    auto verified_result = verify(action, staged);
    if (auto *error = verified_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto record_result = receipt(action, tree);
    if (auto *error = record_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &record = *record_result.value_if();

    return write_record(staged / detail::receipt_filename, record);
}

static Result<Outcome> install_prepared(const Action &action, const fs::path &workspace,
                                        const Cancellation &stop)
{
    auto started_result = start_workspace(workspace);
    if (auto *error = started_result.error_if())
    {
        return Result<Outcome>::failure(std::move(*error));
    }

    const auto staged = workspace / "io" / "installation";
    std::error_code status;
    fs::create_directories(staged, status);
    if (status)
    {
        return Result<Outcome>::failure(
            {ErrorCode::IoFailure, "Cannot create provisioning staging directory: " + status.message()});
    }

    auto materialized_result = materialize(action, workspace, staged, stop);
    if (auto *error = materialized_result.error_if())
    {
        return Result<Outcome>::failure(std::move(*error));
    }

    auto verified_result = verify_staging(action, staged, stop);
    if (auto *error = verified_result.error_if())
    {
        return Result<Outcome>::failure(std::move(*error));
    }

    auto active_result = detail::check_cancellation(stop);
    if (auto *error = active_result.error_if())
    {
        return Result<Outcome>::failure(std::move(*error));
    }

    if (const auto error = platform::move_file(staged, action.destination, false))
    {
        return Result<Outcome>::failure(
            {ErrorCode::IoFailure,
             "Cannot publish verified dependency without replacing existing data: " + error.message()});
    }

    return committed_outcome(workspace, Outcome::Installed);
}

Result<Outcome> prepare(const Action &action, const fs::path &root, const Grants &grants,
                        const Cancellation &stop)
{
    auto active_result = detail::check_cancellation(stop);
    if (auto *error = active_result.error_if())
    {
        return Result<Outcome>::failure(std::move(*error));
    }

    auto current_result = detail::revalidate_action(
        action, root, grants, stop, "Preparation authorization, paths or payload changed. Preview again");
    if (auto *error = current_result.error_if())
    {
        return Result<Outcome>::failure(std::move(*error));
    }

    const auto &current = *current_result.value_if();

    const auto parent = current.destination.parent_path();
    const auto name = control_prefix + current.destination.filename().native();
    DirectoryPins pins;
    auto pinned_result = pins.pin(parent, true);
    if (auto *error = pinned_result.error_if())
    {
        return Result<Outcome>::failure(std::move(*error));
    }

    auto lock_result = acquire(parent / (name + L".lock"), stop);
    if (auto *error = lock_result.error_if())
    {
        return Result<Outcome>::failure(std::move(*error));
    }

    auto locked_result = detail::revalidate_action(
        action, root, grants, stop, "Preparation inputs changed while waiting for the destination lock");
    if (auto *error = locked_result.error_if())
    {
        return Result<Outcome>::failure(std::move(*error));
    }

    const auto &locked = *locked_result.value_if();

    const auto workspace = parent / (name + L".stage");
    auto present_result = detail::exists(locked.destination);
    if (auto *error = present_result.error_if())
    {
        return Result<Outcome>::failure(std::move(*error));
    }

    const auto &present = *present_result.value_if();

    return present ? reuse_prepared(locked, workspace, stop) : install_prepared(locked, workspace, stop);
}
} // namespace dh::provisioning
