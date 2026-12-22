#include "darkhephy/platform_contracts/publication_paths.hpp"
#include <darkhephy/models/legacy/host_target.hpp>
#ifdef _WIN32
#include "windows_handle.hpp"
#include <atomic>
#include <cstdio>
#include <darkhephy/platform_contracts/effects.hpp>
#include <darkhephy/platform_contracts/files.hpp>
#include <darkhephy/platform_contracts/paths.hpp>
#include <darkhephy/platform_contracts/process.hpp>
#include <darkhephy/platform_contracts/windows_observation.hpp>
#include <fcntl.h>
#include <fstream>
#include <io.h>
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

void watch_cancellation()
{
    if (!SetConsoleCtrlHandler(cancel, TRUE))
    {
        throw std::runtime_error("Could not enable run cancellation");
    }
}

bool cancellation_requested() noexcept
{
    return cancelled.load(std::memory_order_relaxed);
}

std::optional<std::string> environment_value(std::string_view name)
{
    const auto key = from_utf8(name).wstring();
    for (DWORD size = 256;;)
    {
        std::wstring value(size, L'\0');
        SetLastError(ERROR_SUCCESS);
        const auto length = GetEnvironmentVariableW(key.c_str(), value.data(), size);
        if (!length)
        {
            const auto error = GetLastError();
            if (error == ERROR_ENVVAR_NOT_FOUND)
            {
                return {};
            }

            if (error != ERROR_SUCCESS)
            {
                throw std::runtime_error("Cannot read public environment input");
            }
        }

        if (length < size)
        {
            value.resize(length);
            return path_utf8(value);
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
} // namespace

std::optional<WindowsExecutable> windows_executable(const std::filesystem::path &path)
{
    std::ifstream executable(path, std::ios::binary);
    IMAGE_DOS_HEADER dos{};
    IMAGE_FILE_HEADER file{};
    WORD format{};
    if (!executable.read(reinterpret_cast<char *>(&dos), sizeof dos) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
        dos.e_lfanew < static_cast<LONG>(sizeof dos))
    {
        return {};
    }

    executable.seekg(dos.e_lfanew);
    if (!read_executable_header(executable, file, format))
    {
        return {};
    }

    if (file.Machine == IMAGE_FILE_MACHINE_AMD64 && format == IMAGE_NT_OPTIONAL_HDR64_MAGIC &&
        file.SizeOfOptionalHeader >= sizeof(IMAGE_OPTIONAL_HEADER64))
    {
        return WindowsExecutable::X64;
    }

    if (file.Machine == IMAGE_FILE_MACHINE_I386 && format == IMAGE_NT_OPTIONAL_HDR32_MAGIC &&
        file.SizeOfOptionalHeader >= sizeof(IMAGE_OPTIONAL_HEADER32))
    {
        return WindowsExecutable::X86;
    }

    return {};
}

std::string_view executable_suffix()
{
    return ".exe";
}

bool executable_file(const std::filesystem::path &path)
{
    DWORD type{};
    return GetBinaryTypeW(std::filesystem::path(path).make_preferred().c_str(), &type) &&
           (type == SCS_32BIT_BINARY || type == SCS_64BIT_BINARY);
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

void binary_stdout()
{
    if (_setmode(_fileno(stdout), _O_BINARY) == -1)
    {
        throw std::runtime_error("Cannot select binary output for the UGS configuration preview");
    }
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

PathKind inspect_path(const fs::path &path)
{
    const auto attributes = GetFileAttributesW(platform::native_path_for_io(path).c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES)
    {
        const auto error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)
        {
            return PathKind::Missing;
        }

        throw fs::filesystem_error("Cannot inspect artifact path", path,
                                   std::error_code(static_cast<int>(error), std::system_category()));
    }

    if (attributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE))
    {
        throw std::invalid_argument("Linked or special artifact path: " + generic_path_utf8(path));
    }

    return (attributes & FILE_ATTRIBUTE_DIRECTORY) ? PathKind::Directory : PathKind::File;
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

void with_session_lock(std::wstring_view name, const std::function<void()> &checkpoint,
                       const std::function<void()> &work, std::string_view open_error,
                       std::string_view acquire_error)
{
    const auto mutex = windows::own_handle(CreateMutexW(nullptr, FALSE, std::wstring(name).c_str()));
    if (!mutex)
    {
        throw std::runtime_error(std::string(open_error));
    }

    DWORD result;
    do
    {
        checkpoint();
        result = WaitForSingleObject(mutex.get(), 250);
    } while (result == WAIT_TIMEOUT);

    if (result != WAIT_OBJECT_0 && result != WAIT_ABANDONED)
    {
        throw std::runtime_error(std::string(acquire_error));
    }

    const std::unique_ptr<void, decltype(&ReleaseMutex)> ownership(mutex.get(), ReleaseMutex);
    work();
}

fs::path system_command_interpreter()
{
    const auto directory = windows_system_directory();
    if (!directory)
    {
        throw std::runtime_error("Could not locate the Windows system command interpreter");
    }

    return *directory / "cmd.exe";
}

bool same_path_component(const fs::path &left, const fs::path &right)
{
    const auto l = left.generic_wstring();
    const auto r = right.generic_wstring();
    return CompareStringOrdinal(l.c_str(), -1, r.c_str(), -1, TRUE) == CSTR_EQUAL;
}

} // namespace dh::platform
#endif
