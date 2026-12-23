#include <memory>
#include <platform_contracts/windows_observation.hpp>
#include <type_traits>
#include <windows.h>

#pragma comment(lib, "Advapi32.lib")
#pragma comment(lib, "Version.lib")

namespace dh::platform
{
namespace
{
HKEY native_hive(RegistryHive hive)
{
    return hive == RegistryHive::Machine ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER;
}

bool absent_registry_value(LSTATUS status)
{
    return status == ERROR_FILE_NOT_FOUND || status == ERROR_PATH_NOT_FOUND;
}
} // namespace

Result<std::optional<std::wstring>> registry_string(RegistryHive hive, const std::wstring &key,
                                                    const wchar_t *name, RegistryString format,
                                                    std::string_view failure)
{
    const DWORD flags = RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY |
                        (format == RegistryString::Expandable ? RRF_RT_REG_EXPAND_SZ : 0);
    const auto read = [&](void *output, DWORD &bytes) {
        return RegGetValueW(native_hive(hive), key.c_str(), name, flags, nullptr, output, &bytes);
    };
    DWORD bytes{};
    const auto status = read(nullptr, bytes);
    if (absent_registry_value(status) ||
        (format == RegistryString::Expandable && status == ERROR_UNSUPPORTED_TYPE))
    {
        return Result<std::optional<std::wstring>>::success();
    }

    if (status != ERROR_SUCCESS)
    {
        return Result<std::optional<std::wstring>>::failure(
            {ErrorCode::IoFailure, std::string(failure) + " (Windows error " + std::to_string(status) + ")"});
    }

    std::vector<wchar_t> value(bytes / sizeof(wchar_t) + 1);
    const auto copied = read(value.data(), bytes);
    if (copied != ERROR_SUCCESS)
    {
        return Result<std::optional<std::wstring>>::failure(
            {ErrorCode::IoFailure, std::string(failure) + " (Windows error " + std::to_string(copied) + ")"});
    }

    return Result<std::optional<std::wstring>>::success(std::wstring(value.data()));
}

Result<std::vector<std::wstring>> registry_subkeys(RegistryHive hive, const std::wstring &path,
                                                   std::string_view failure)
{
    HKEY opened{};
    const auto status =
        RegOpenKeyExW(native_hive(hive), path.c_str(), 0, KEY_READ | KEY_WOW64_64KEY, &opened);
    if (absent_registry_value(status))
    {
        return Result<std::vector<std::wstring>>::success();
    }

    if (status != ERROR_SUCCESS)
    {
        return Result<std::vector<std::wstring>>::failure(
            {ErrorCode::IoFailure, std::string(failure) + " (Windows error " + std::to_string(status) + ")"});
    }

    const std::unique_ptr<std::remove_pointer_t<HKEY>, decltype(&RegCloseKey)> key(opened, RegCloseKey);
    constexpr DWORD max_key_name = 255;
    std::vector<std::wstring> names;
    for (DWORD index = 0;; ++index)
    {
        std::array<wchar_t, max_key_name + 1> name{};
        auto size = static_cast<DWORD>(name.size());
        const auto found =
            RegEnumKeyExW(key.get(), index, name.data(), &size, nullptr, nullptr, nullptr, nullptr);
        if (found == ERROR_NO_MORE_ITEMS)
        {
            return Result<std::vector<std::wstring>>::success(std::move(names));
        }

        if (found != ERROR_SUCCESS)
        {
            return Result<std::vector<std::wstring>>::failure(
                {ErrorCode::IoFailure,
                 std::string(failure) + " (Windows error " + std::to_string(found) + ")"});
        }

        names.emplace_back(name.data(), size);
    }
}

std::optional<std::array<unsigned, 4>> windows_binary_version(const std::filesystem::path &path,
                                                              BinaryVersionResource resource)
{
    DWORD unused{};
    const auto size = GetFileVersionInfoSizeW(path.c_str(), &unused);
    if (size == 0)
    {
        return {};
    }

    std::vector<char> buffer(size);
    void *data{};
    UINT length{};
    if (!GetFileVersionInfoW(path.c_str(), 0, size, buffer.data()) ||
        !VerQueryValueW(buffer.data(), L"\\", &data, &length) || length < sizeof(VS_FIXEDFILEINFO))
    {
        return {};
    }

    const auto *info = static_cast<const VS_FIXEDFILEINFO *>(data);
    const auto product = resource == BinaryVersionResource::Product;
    const auto high = product ? info->dwProductVersionMS : info->dwFileVersionMS;
    const auto low = product ? info->dwProductVersionLS : info->dwFileVersionLS;
    return std::array<unsigned, 4>{HIWORD(high), LOWORD(high), HIWORD(low), LOWORD(low)};
}

WindowsHost windows_host()
{
    USHORT process{}, native{};
    if (IsWow64Process2(GetCurrentProcess(), &process, &native))
    {
        if (native == IMAGE_FILE_MACHINE_ARM64)
        {
            return WindowsHost::Arm64;
        }

        if (native == IMAGE_FILE_MACHINE_AMD64 && process == IMAGE_FILE_MACHINE_UNKNOWN)
        {
            return WindowsHost::X64;
        }
    }

    return WindowsHost::Unknown;
}

std::optional<std::filesystem::path> windows_system_directory()
{
    std::array<wchar_t, MAX_PATH> path{};
    const auto length = GetSystemDirectoryW(path.data(), static_cast<UINT>(path.size()));
    if (!length || length >= path.size())
    {
        return {};
    }

    return std::filesystem::path(path.data());
}

bool readable_windows_path_without_reparse_point(const std::filesystem::path &path)
{
    const auto attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0;
}
} // namespace dh::platform
