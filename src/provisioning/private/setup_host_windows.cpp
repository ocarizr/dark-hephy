#include "setup_internals.hpp"
#include <artifacts/publication_compatibility.hpp>
#include <environment/dependency_inspection.hpp>
#include <platform_contracts/effects.hpp>
#include <platform_contracts/legacy/paths.hpp>
#define NOMINMAX
#include <algorithm>
#include <chrono>
#include <fstream>
#include <thread>
#include <utility>
#include <vector>
#include <windows.h>

namespace dh::provisioning
{
namespace fs = std::filesystem;

namespace
{
constexpr auto control_prefix = L".darkhephy-prepare-";
constexpr auto owner_directory = ".owner-v1";
constexpr auto lock_timeout = std::chrono::minutes(5);
constexpr auto lock_poll = std::chrono::milliseconds(50);
constexpr size_t max_entries = 100'000;

[[noreturn]] void windows_error(std::string_view message, const fs::path &path, DWORD error = GetLastError())
{
    throw fs::filesystem_error(std::string(message), path,
                               std::error_code(static_cast<int>(error), std::system_category()));
}

class Handle
{
  public:
    explicit Handle(HANDLE value) : value(value)
    {
    }

    ~Handle()
    {
        if (value != INVALID_HANDLE_VALUE)
        {
            CloseHandle(value);
        }
    }

    Handle(Handle &&other) noexcept : value(std::exchange(other.value, INVALID_HANDLE_VALUE))
    {
    }

    Handle(const Handle &) = delete;
    Handle &operator=(const Handle &) = delete;

    HANDLE get() const
    {
        return value;
    }

  private:
    HANDLE value;
};

class DirectoryPins
{
  public:
    explicit DirectoryPins(const fs::path &path, bool create_leaf = false)
    {
        auto current = path.root_path();
        for (const auto &component : path.relative_path())
        {
            current /= component;
            if (create_leaf && current == path)
            {
                fs::create_directory(current);
            }

            Handle handle(CreateFileW(current.c_str(), FILE_READ_ATTRIBUTES,
                                      FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                      FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
            if (handle.get() == INVALID_HANDLE_VALUE)
            {
                windows_error("Cannot pin provisioning directory", current);
            }

            BY_HANDLE_FILE_INFORMATION info{};
            if (!GetFileInformationByHandle(handle.get(), &info) ||
                !(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
                (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
            {
                throw Error(Failure::Unavailable, "Unsafe provisioning directory: " + path_utf8(current));
            }

            directories.push_back(std::move(handle));
        }
    }

  private:
    std::vector<Handle> directories;
};

Handle acquire(const fs::path &path, const Cancellation &stop)
{
    const auto deadline = platform::MonotonicClock::now() + lock_timeout;
    for (;;)
    {
        detail::check_cancellation(stop);
        Handle handle(CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                                  FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
        if (handle.get() != INVALID_HANDLE_VALUE)
        {
            BY_HANDLE_FILE_INFORMATION info{};
            if (!GetFileInformationByHandle(handle.get(), &info) ||
                GetFileType(handle.get()) != FILE_TYPE_DISK || info.nNumberOfLinks != 1 ||
                (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
            {
                throw Error(Failure::Conflict, "Unsafe provisioning lock: " + path_utf8(path));
            }

            return handle;
        }

        const auto error = GetLastError();
        if (error != ERROR_SHARING_VIOLATION && error != ERROR_LOCK_VIOLATION)
        {
            windows_error("Cannot open provisioning lock", path, error);
        }

        if (platform::MonotonicClock::now() >= deadline)
        {
            throw Error(Failure::Conflict, "Timed out waiting for provisioning lock: " + path_utf8(path));
        }

        std::this_thread::sleep_for(lock_poll);
    }
}

void write_record(const fs::path &path, std::string_view record)
{
    Handle file(CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_FLAG_OPEN_REPARSE_POINT,
                            nullptr));
    if (file.get() == INVALID_HANDLE_VALUE)
    {
        windows_error("Cannot create provisioning record", path);
    }

    DWORD written{};
    const auto bytes = static_cast<DWORD>(record.size());
    if (!WriteFile(file.get(), record.data(), bytes, &written, nullptr) || written != bytes ||
        !FlushFileBuffers(file.get()))
    {
        windows_error("Cannot flush provisioning record", path);
    }
}

bool matches_record(const fs::path &path, std::string_view expected)
{
    if (!detail::exists(path))
    {
        return false;
    }

    const auto evidence = artifacts::measure(path);
    return evidence.bytes == expected.size() && evidence.sha256 == artifacts::sha256(expected);
}

// Reparse points are removed as leaves. Never traverse them while reclaiming installer output.
void remove_private(const fs::path &path)
{
    const auto attributes = GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES)
    {
        windows_error("Cannot inspect private provisioning data", path);
    }

    if ((attributes & FILE_ATTRIBUTE_DIRECTORY) && !(attributes & FILE_ATTRIBUTE_REPARSE_POINT))
    {
        for (const auto &entry : fs::directory_iterator(path))
        {
            remove_private(entry.path());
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
        windows_error("Cannot remove private provisioning data", path);
    }
}

void reclaim_workspace(const fs::path &workspace)
{
    if (!detail::exists(workspace))
    {
        return;
    }

    const auto check_directory = [](const fs::path &path) {
        const auto attrs = GetFileAttributesW(path.c_str());
        return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) &&
               !(attrs & FILE_ATTRIBUTE_REPARSE_POINT);
    };
    const auto owner = workspace / owner_directory;
    if (!check_directory(workspace) ||
        (!fs::is_empty(workspace) && (!check_directory(owner) || !fs::is_empty(owner))))
    {
        throw Error(Failure::Conflict,
                    "Inspect unrecognized provisioning workspace: " + path_utf8(workspace));
    }

    for (const auto &entry : fs::directory_iterator(workspace))
    {
        if (entry.path() != owner)
        {
            remove_private(entry.path());
        }
    }

    // Remove the owner marker last so interrupted reclamation can be retried.
    if (detail::exists(owner))
    {
        remove_private(owner);
    }

    remove_private(workspace);
}

void start_workspace(const fs::path &workspace)
{
    reclaim_workspace(workspace);
    if (!fs::create_directory(workspace) || !fs::create_directory(workspace / owner_directory))
    {
        throw Error(Failure::Conflict, "Cannot reserve a private provisioning workspace");
    }
}

void reclaim_committed_workspace(const fs::path &workspace)
{
    try
    {
        reclaim_workspace(workspace);
    }
    catch (const std::exception &)
    {
        // The receipt is already published. Preserve debris that could not be safely reclaimed.
    }
}

void reject_streams(const fs::path &path)
{
    WIN32_FIND_STREAM_DATA stream{};
    const auto search = FindFirstStreamW(path.c_str(), FindStreamInfoStandard, &stream, 0);
    if (search == INVALID_HANDLE_VALUE)
    {
        const auto error = GetLastError();
        if (error != ERROR_HANDLE_EOF)
        {
            windows_error("Cannot inspect provisioning data streams", path, error);
        }

        return;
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
        throw Error(Failure::Integrity, "Named data streams are unsupported: " + path_utf8(path));
    }

    if (error != ERROR_HANDLE_EOF)
    {
        windows_error("Cannot inspect provisioning data streams", path, error);
    }
}

void flush_output(const fs::path &path)
{
    Handle file(CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                            FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    if (file.get() == INVALID_HANDLE_VALUE || !FlushFileBuffers(file.get()))
    {
        windows_error("Cannot flush prepared dependency file", path);
    }
}

bool receipt_name(const fs::path &name)
{
    return artifacts::contains_path(fs::path(detail::receipt_filename), name);
}

std::map<fs::path, std::optional<artifacts::FileEvidence>> inspect_tree(
    const fs::path &directory, bool installed, const Cancellation &stop, const fs::path &copy_to = {},
    bool flush = false, size_t limit = max_entries)
{
    const DirectoryPins pins(directory);
    reject_streams(directory);
    std::map<fs::path, std::optional<artifacts::FileEvidence>> entries;
    for (const auto &entry : fs::recursive_directory_iterator(directory))
    {
        detail::check_cancellation(stop);
        const auto relative = entry.path().lexically_relative(directory);
        artifacts::validate_path_component(path_utf8(entry.path().filename()));
        const auto attributes = GetFileAttributesW(entry.path().c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES ||
            (attributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE)))
        {
            throw Error(Failure::Integrity, "Unsafe entry in provisioning payload: " + path_utf8(relative));
        }

        reject_streams(entry.path());
        if (receipt_name(relative))
        {
            if (installed && relative == detail::receipt_filename && entry.is_regular_file())
            {
                continue;
            }

            throw Error(Failure::Integrity, "Reserved provisioning receipt path in payload");
        }

        if (entries.size() == limit)
        {
            throw Error(Failure::Integrity, "Provisioning payload exceeds the file count limit");
        }

        if (attributes & FILE_ATTRIBUTE_DIRECTORY)
        {
            if (!copy_to.empty() && !fs::create_directory(copy_to / relative))
            {
                throw Error(Failure::Integrity, "Conflicting staged directory: " + path_utf8(relative));
            }

            entries.emplace(relative, std::nullopt);
        }
        else
        {
            const auto evidence =
                copy_to.empty() ? artifacts::measure(entry.path(), [&] { detail::check_cancellation(stop); })
                                : artifacts::copy_verified_file(entry.path(), copy_to / relative,
                                                                [&] { detail::check_cancellation(stop); });
            if (flush)
            {
                flush_output(entry.path());
            }

            entries.emplace(relative, evidence);
        }
    }

    return entries;
}

std::string receipt(const Action &action, std::string_view tree)
{
    auto kind = environment::kind_name(action.id.kind);
    if (auto *error = kind.error_if())
    {
        throw Error(Failure::Integrity, std::move(error->message));
    }

    return std::string(action_name(action.provider)) + '\n' + std::string(*kind.value_if()) + '\n' +
           action.id.name + '\n' + environment::version_text(action.version) + '\n' + action.identity + '\n' +
           artifacts::sha256(tree) + '\n';
}

void verify(const Action &action, const fs::path &path)
{
    auto observation = observe_custom_installation(path, action.id.kind);
    if (auto *error = observation.error_if())
    {
        throw Error(Failure::Integrity,
                    "Prepared dependency failed exact-version inspection. " + std::move(error->message));
    }

    const auto &observed = *observation.value_if();
    if (observed.state != environment::ObservationState::present || observed.version != action.version)
    {
        throw Error(Failure::Integrity,
                    "Prepared dependency failed exact-version inspection. " + observed.detail);
    }
}

void materialize(const Action &action, const fs::path &workspace, const fs::path &installation,
                 const Cancellation &stop)
{
    switch (action.provider)
    {
    case Provider::StagedDirectory:
        inspect_tree(action.source, false, stop, installation);
        break;
    case Provider::ManagedArchive:
    case Provider::UnattendedInstaller: {
        const auto file = workspace / (executes_payload(action.provider) ? "installer.exe" : "archive.tar");
        const DirectoryPins source_pins(action.source.parent_path());
        const auto copied =
            artifacts::copy_verified_file(action.source, file, [&] { detail::check_cancellation(stop); });
        if (copied.sha256 != action.identity)
        {
            throw Error(Failure::Integrity, "The operator payload changed before it could be staged");
        }

        if (executes_payload(action.provider))
        {
            detail::run_installer(file, installation.parent_path(), installation, stop);
        }
        else
        {
            auto scanned = detail::scan_archive(file, installation, stop);
            if (auto *error = scanned.error_if())
            {
                const auto failure = error->code == ErrorCode::Cancelled           ? Failure::Cancelled
                                     : error->code == ErrorCode::DependencyFailure ? Failure::Integrity
                                                                                   : Failure::Unavailable;
                throw Error(failure, std::move(error->message));
            }
        }

        break;
    }
    }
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

void detail::check_cancellation(const Cancellation &stop)
{
    if (stop && stop())
    {
        throw Error(Failure::Cancelled, cancellation_reason);
    }
}

std::string detail::inventory(const fs::path &directory, bool installed, const Cancellation &stop, bool flush)
{
    std::string tree;
    for (const auto &[path, evidence] : inspect_tree(directory, installed, stop, {}, flush))
    {
        tree += artifacts::json_string(path_utf8(path)) + ' ';
        if (evidence)
        {
            tree += std::to_string(evidence->bytes) + ' ' + evidence->sha256;
        }

        tree += '\n';
    }

    return tree;
}

std::string detail::machine_layout_identity(const fs::path &directory, const Cancellation &stop)
{
    constexpr size_t max_machine_layout_entries = 8192;
    std::map<std::string, std::string> entries;
    for (const auto &[path, evidence] :
         inspect_tree(directory, false, stop, {}, false, max_machine_layout_entries))
    {
        auto portable = path_utf8(path);
        std::ranges::replace(portable, '\\', '/');
        entries.emplace(std::move(portable),
                        evidence ? std::to_string(evidence->bytes) + ' ' + evidence->sha256 : "");
    }

    std::string tree;
    for (const auto &[path, contents] : entries)
    {
        tree += artifacts::json_string(path) + ' ' + contents + '\n';
    }

    return artifacts::sha256(tree);
}

Result<Outcome> prepare(const Action &action, const fs::path &root, const Grants &grants,
                        const Cancellation &stop)
{
    try
    {
        detail::check_cancellation(stop);
        auto proposed = detail::revalidate_action(
            action, root, grants, stop, "Preparation authorization, paths or payload changed. Preview again");
        if (auto *error = proposed.error_if())
        {
            return Result<Outcome>::failure(std::move(*error));
        }

        const auto &current = *proposed.value_if();
        const auto parent = current.destination.parent_path();
        const auto name = control_prefix + current.destination.filename().wstring();
        const DirectoryPins pins(parent, true);
        const auto lock = acquire(parent / (name + L".lock"), stop);
        auto rechecked = detail::revalidate_action(
            action, root, grants, stop, "Preparation inputs changed while waiting for the destination lock");
        if (auto *error = rechecked.error_if())
        {
            return Result<Outcome>::failure(std::move(*error));
        }

        const auto &locked = *rechecked.value_if();
        const auto workspace = parent / (name + L".stage");
        if (detail::exists(locked.destination))
        {
            const auto tree = detail::inventory(locked.destination, true, stop);
            if (!matches_record(locked.destination / detail::receipt_filename, receipt(locked, tree)))
            {
                return Result<Outcome>::failure(
                    {ErrorCode::InvalidState, "Existing dependency has no matching verified receipt: " +
                                                  path_utf8(locked.destination)});
            }

            verify(locked, locked.destination);
            reclaim_committed_workspace(workspace);
            return Result<Outcome>::success(Outcome::Reused);
        }

        start_workspace(workspace);
        const auto staged = workspace / "io" / "installation";
        std::error_code status;
        fs::create_directories(staged, status);
        if (status)
        {
            return Result<Outcome>::failure(
                {ErrorCode::IoFailure, "Cannot create provisioning staging directory: " + status.message()});
        }

        materialize(locked, workspace, staged, stop);
        const auto tree = detail::inventory(staged, false, stop, true);
        if ((locked.provider == Provider::StagedDirectory && artifacts::sha256(tree) != locked.identity))
        {
            return Result<Outcome>::failure(
                {ErrorCode::DependencyFailure, "The staged dependency contents changed during preparation"});
        }

        verify(locked, staged);
        write_record(staged / detail::receipt_filename, receipt(locked, tree));
        detail::check_cancellation(stop);
        if (const auto error = platform::move_file(staged, locked.destination, false))
        {
            return Result<Outcome>::failure(
                {ErrorCode::IoFailure,
                 "Cannot publish verified dependency without replacing existing data: " + error.message()});
        }

        reclaim_committed_workspace(workspace);
        return Result<Outcome>::success(Outcome::Installed);
    }
    catch (const Error &error)
    {
        return Result<Outcome>::failure({error_code(error.failure), error.what()});
    }
    catch (const std::filesystem::filesystem_error &error)
    {
        return Result<Outcome>::failure({ErrorCode::IoFailure, error.what()});
    }
    catch (const std::invalid_argument &error)
    {
        return Result<Outcome>::failure({ErrorCode::Unavailable, error.what()});
    }
    catch (const std::runtime_error &error)
    {
        return Result<Outcome>::failure({ErrorCode::Unavailable, error.what()});
    }
}
} // namespace dh::provisioning
