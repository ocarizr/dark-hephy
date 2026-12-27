#include <models/legacy/host_target.hpp>
#include <platform_contracts/publication_paths.hpp>
#ifdef _WIN32
#include "windows_handle.hpp"
#include <atomic>
#include <cstdio>
#include <fcntl.h>
#include <fstream>
#include <io.h>
#include <platform_contracts/effects.hpp>
#include <platform_contracts/files.hpp>
#include <platform_contracts/legacy/paths.hpp>
#include <platform_contracts/process.hpp>
#include <platform_contracts/windows_observation.hpp>
#include <stdexcept>

namespace dh
{
HostTarget current_host_target() noexcept
{
    return HostTarget::Windows;
}
} // namespace dh

namespace fs = std::filesystem;

namespace dh::platform
{
namespace
{
std::atomic_bool cancelled{false};

BOOL WINAPI cancel(DWORD event)
{
    if (event == CTRL_C_EVENT || event == CTRL_BREAK_EVENT)
    {
        cancelled.store(true, std::memory_order_relaxed);
        return TRUE;
    }

    return FALSE;
}
} // namespace

Result<void> watch_cancellation()
{
    if (!SetConsoleCtrlHandler(cancel, TRUE))
    {
        return Result<void>::failure({ErrorCode::IoFailure, "Could not enable run cancellation"});
    }

    return Result<void>::success();
}

bool cancellation_requested() noexcept
{
    return cancelled.load(std::memory_order_relaxed);
}

Result<std::optional<std::string>> environment_value(std::string_view name)
{
    auto key = path_from_utf8(name);
    if (!key || name.empty() || name.find('\0') != name.npos)
    {
        return Result<std::optional<std::string>>::failure(
            {ErrorCode::InvalidInput, "Invalid environment input name"});
    }

    for (DWORD size = 256;;)
    {
        std::wstring value(size, L'\0');
        SetLastError(ERROR_SUCCESS);
        const auto length = GetEnvironmentVariableW(key.value_if()->c_str(), value.data(), size);
        if (!length)
        {
            const auto error = GetLastError();
            if (error == ERROR_ENVVAR_NOT_FOUND)
            {
                return Result<std::optional<std::string>>::success();
            }

            if (error != ERROR_SUCCESS)
            {
                return Result<std::optional<std::string>>::failure(
                    {ErrorCode::IoFailure,
                     "Cannot read public environment input (Windows error " + std::to_string(error) + ")"});
            }
        }

        if (length < size)
        {
            value.resize(length);
            auto converted = path_to_utf8(value);
            if (auto *error = converted.error_if())
            {
                return Result<std::optional<std::string>>::failure(std::move(*error));
            }

            return Result<std::optional<std::string>>::success(std::move(*converted.value_if()));
        }

        size = length;
    }
}

std::filesystem::path native_path_for_io(const std::filesystem::path &path)
{
    auto native = std::filesystem::path(path).make_preferred().native();
    if (native.starts_with(L"\\\\"))
    {
        return L"\\\\?\\UNC\\" + native.substr(2);
    }

    return L"\\\\?\\" + native;
}

namespace
{
bool read_executable_header(std::ifstream &executable, IMAGE_FILE_HEADER &file, WORD &format)
{
    DWORD signature{};
    return executable.read(reinterpret_cast<char *>(&signature), sizeof signature) &&
           executable.read(reinterpret_cast<char *>(&file), sizeof file) &&
           executable.read(reinterpret_cast<char *>(&format), sizeof format) &&
           signature == IMAGE_NT_SIGNATURE && (file.Characteristics & IMAGE_FILE_EXECUTABLE_IMAGE) &&
           !(file.Characteristics & IMAGE_FILE_DLL) && file.NumberOfSections;
}

using ExecutableFormat = Result<std::optional<WindowsExecutable>>;

ExecutableFormat inspect_unopened_executable(const fs::path &path)
{
    std::error_code status;
    const auto file = fs::status(path, status);
    if (status == std::errc::no_such_file_or_directory || status == std::errc::not_a_directory ||
        (!status && !fs::is_regular_file(file)))
    {
        return ExecutableFormat::success();
    }

    return ExecutableFormat::failure({ErrorCode::IoFailure, "Cannot open Windows executable for inspection"});
}

ExecutableFormat header_read_failure(const std::ifstream &file)
{
    if (file.eof() && !file.bad())
    {
        return ExecutableFormat::success();
    }

    return ExecutableFormat::failure({ErrorCode::IoFailure, "Cannot read Windows executable header"});
}
} // namespace

Result<std::optional<WindowsExecutable>> windows_executable(const std::filesystem::path &path)
{
    std::ifstream executable(path, std::ios::binary);
    if (!executable)
    {
        return inspect_unopened_executable(path);
    }

    IMAGE_DOS_HEADER dos{};
    if (!executable.read(reinterpret_cast<char *>(&dos), sizeof dos))
    {
        return header_read_failure(executable);
    }

    if (dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < static_cast<LONG>(sizeof dos))
    {
        return ExecutableFormat::success();
    }

    IMAGE_FILE_HEADER file{};
    WORD format{};
    executable.seekg(dos.e_lfanew);
    if (!read_executable_header(executable, file, format))
    {
        return executable ? ExecutableFormat::success() : header_read_failure(executable);
    }

    if (file.Machine == IMAGE_FILE_MACHINE_AMD64 && format == IMAGE_NT_OPTIONAL_HDR64_MAGIC &&
        file.SizeOfOptionalHeader >= sizeof(IMAGE_OPTIONAL_HEADER64))
    {
        return ExecutableFormat::success(WindowsExecutable::X64);
    }

    if (file.Machine == IMAGE_FILE_MACHINE_I386 && format == IMAGE_NT_OPTIONAL_HDR32_MAGIC &&
        file.SizeOfOptionalHeader >= sizeof(IMAGE_OPTIONAL_HEADER32))
    {
        return ExecutableFormat::success(WindowsExecutable::X86);
    }

    return ExecutableFormat::success();
}

std::string_view executable_suffix()
{
    return ".exe";
}

Result<bool> executable_file(const std::filesystem::path &path)
{
    DWORD type{};
    if (GetBinaryTypeW(fs::path(path).make_preferred().c_str(), &type))
    {
        return Result<bool>::success(type == SCS_32BIT_BINARY || type == SCS_64BIT_BINARY);
    }

    const auto status = GetLastError();
    if (status == ERROR_FILE_NOT_FOUND || status == ERROR_PATH_NOT_FOUND || status == ERROR_BAD_EXE_FORMAT)
    {
        return Result<bool>::success(false);
    }

    const std::error_code error(static_cast<int>(status), std::system_category());
    return Result<bool>::failure(
        {ErrorCode::IoFailure, "Cannot inspect executable type: " + error.message()});
}

std::error_code move_file(const std::filesystem::path &from, const std::filesystem::path &to, bool replace)
{
    const DWORD flags = MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0);
    if (MoveFileExW(from.c_str(), to.c_str(), flags))
    {
        return {};
    }

    return {static_cast<int>(GetLastError()), std::system_category()};
}

// This capability uses a sharing-denied open on Windows. It never deletes the lock file.
struct ExclusiveFileLock::State
{
    windows::Handle file;
};

ExclusiveFileLock::ExclusiveFileLock(std::unique_ptr<State> state) : state_(std::move(state))
{
}

ExclusiveFileLock::~ExclusiveFileLock() = default;

std::unique_ptr<ExclusiveFileLock> ExclusiveFileLock::try_open(const std::filesystem::path &path,
                                                               std::error_code &error)
{
    auto file =
        windows::own_handle(CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_ALWAYS,
                                        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    if (!file)
    {
        error = {static_cast<int>(GetLastError()), std::system_category()};
        return {};
    }

    error.clear();
    auto state = std::make_unique<State>(State{std::move(file)});
    return std::unique_ptr<ExclusiveFileLock>(new ExclusiveFileLock(std::move(state)));
}

Result<void> binary_stdout()
{
    if (_setmode(_fileno(stdout), _O_BINARY) == -1)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Cannot select binary output for the UGS configuration preview"});
    }

    return Result<void>::success();
}

ExclusiveWrite create_exclusive_file(const std::filesystem::path &path, std::string_view bytes)
{
    auto *file = _wfopen(path.c_str(), L"wbx");
    if (!file)
    {
        return ExclusiveWrite::CannotCreate;
    }

    const auto written = std::fwrite(bytes.data(), 1, bytes.size(), file);
    const auto closed = std::fclose(file);
    return written == bytes.size() && closed == 0 ? ExclusiveWrite::Complete : ExclusiveWrite::Incomplete;
}

Result<PathKind> inspect_path(const fs::path &path)
{
    const auto attributes = GetFileAttributesW(platform::native_path_for_io(path).c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES)
    {
        const auto error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)
        {
            return Result<PathKind>::success(PathKind::Missing);
        }

        return Result<PathKind>::failure(
            {ErrorCode::IoFailure,
             "Cannot inspect artifact path (Windows error " + std::to_string(error) + ")"});
    }

    if (attributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE))
    {
        auto text = generic_path_to_utf8(path);
        if (auto *error = text.error_if())
        {
            return Result<PathKind>::failure(std::move(*error));
        }

        return Result<PathKind>::failure(
            {ErrorCode::InvalidInput, "Linked or special artifact path: " + *text.value_if()});
    }

    return Result<PathKind>::success((attributes & FILE_ATTRIBUTE_DIRECTORY) ? PathKind::Directory
                                                                             : PathKind::File);
}

bool is_share_root(const fs::path &path)
{
    const auto name = path.root_name().generic_wstring();
    const auto relative = path.relative_path();
    return name.starts_with(L"//") && relative == relative.filename();
}

bool host_path_less(const fs::path &left, const fs::path &right)
{
    return CompareStringOrdinal(left.c_str(), -1, right.c_str(), -1, TRUE) == CSTR_LESS_THAN;
}

Result<void> with_session_lock(std::wstring_view name, const std::function<Result<void>()> &checkpoint,
                               const std::function<Result<void>()> &work, std::string_view open_error,
                               std::string_view acquire_error)
{
    if (!checkpoint || !work)
    {
        return Result<void>::failure({ErrorCode::InvalidState, "Missing session lock callback"});
    }

    const auto mutex = windows::own_handle(CreateMutexW(nullptr, FALSE, std::wstring(name).c_str()));
    if (!mutex)
    {
        const auto status = GetLastError();
        return Result<void>::failure({ErrorCode::IoFailure, std::string(open_error) + " (Windows error " +
                                                                std::to_string(status) + ")"});
    }

    DWORD result;
    do
    {
        auto allowed = checkpoint();
        if (!allowed)
        {
            return allowed;
        }

        result = WaitForSingleObject(mutex.get(), 250);
    } while (result == WAIT_TIMEOUT);

    if (result != WAIT_OBJECT_0 && result != WAIT_ABANDONED)
    {
        const auto status = GetLastError();
        return Result<void>::failure({ErrorCode::IoFailure, std::string(acquire_error) + " (Windows error " +
                                                                std::to_string(status) + ")"});
    }

    std::unique_ptr<void, decltype(&ReleaseMutex)> ownership(mutex.get(), ReleaseMutex);
    auto worked = work();
    if (!ReleaseMutex(ownership.release()))
    {
        const auto status = GetLastError();
        const auto failure =
            "Could not release the session lock (Windows error " + std::to_string(status) + ")";
        if (auto *error = worked.error_if())
        {
            error->message += "; " + failure;
        }
        else
        {
            return Result<void>::failure({ErrorCode::IoFailure, failure});
        }
    }

    return worked;
}

Result<fs::path> system_command_interpreter()
{
    const auto directory = windows_system_directory();
    if (!directory)
    {
        return Result<fs::path>::failure(
            {ErrorCode::Unavailable, "Could not locate the Windows system command interpreter"});
    }

    return Result<fs::path>::success(*directory / "cmd.exe");
}

bool same_path_component(const fs::path &left, const fs::path &right)
{
    const auto l = left.generic_wstring();
    const auto r = right.generic_wstring();
    return CompareStringOrdinal(l.c_str(), -1, r.c_str(), -1, TRUE) == CSTR_EQUAL;
}

} // namespace dh::platform
#endif
