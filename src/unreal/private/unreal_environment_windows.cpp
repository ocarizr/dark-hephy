#include "darkhephy/unreal/unreal_environment.hpp"

#ifdef _WIN32
#include "unreal_detail.hpp"
#include "unreal_windows_prerequisites.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <type_traits>
#define NOMINMAX
#include <windows.h>

#pragma comment(lib, "Advapi32.lib")
#pragma comment(lib, "Version.lib")

namespace fs = std::filesystem;

namespace dh
{
namespace unreal_discovery
{
using namespace unreal_requirements;
using environment::Observation;
using environment::ObservationState;
using environment::RequirementKind;
using environment::Version;
using environment::VersionConstraint;
using unreal_detail::utf8;

namespace
{
constexpr auto toolchain_root_variable = L"DARKHEPHY_MSVC_ROOT";
constexpr auto sdk_root_variable = L"DARKHEPHY_WINDOWS_SDK_ROOT";
constexpr auto msvc_layout = "VC/Tools/MSVC";

fs::path host_path(const wchar_t *variable)
{
    if (const auto *value = _wgetenv(variable))
    {
        return fs::path(value);
    }

    return {};
}

} // namespace

std::vector<fs::path> directories(const fs::path &root)
{
    std::vector<fs::path> result;
    if (fs::is_directory(root))
    {
        for (const auto &entry : fs::directory_iterator(root))
        {
            if (entry.is_directory())
            {
                result.push_back(entry.path());
            }
        }
    }

    std::ranges::sort(result);
    return result;
}

std::vector<fs::path> toolchain_roots()
{
    if (auto configured = host_path(toolchain_root_variable); !configured.empty())
    {
        return {std::move(configured)};
    }

    std::vector<fs::path> roots;
    if (const auto active = host_path(L"VSINSTALLDIR"); active.is_absolute())
    {
        roots.push_back(active / msvc_layout);
    }

    for (const auto *variable : {L"ProgramFiles", L"ProgramFiles(x86)"})
    {
        const auto programs = host_path(variable);
        if (!programs.is_absolute())
        {
            continue;
        }

        for (const auto &release : directories(programs / "Microsoft Visual Studio"))
        {
            for (const auto &edition : directories(release))
            {
                roots.push_back(edition / msvc_layout);
            }
        }
    }

    return roots;
}

fs::path windows_sdk_root()
{
    if (auto configured = host_path(sdk_root_variable); !configured.empty())
    {
        return configured;
    }

    constexpr auto key = L"SOFTWARE\\Microsoft\\Windows Kits\\Installed Roots";
    constexpr auto value = L"KitsRoot10";
    constexpr auto flags = RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY;
    DWORD bytes{};
    const auto status = RegGetValueW(HKEY_LOCAL_MACHINE, key, value, flags, nullptr, nullptr, &bytes);
    if (status == ERROR_FILE_NOT_FOUND || status == ERROR_PATH_NOT_FOUND)
    {
        return {};
    }

    if (status != ERROR_SUCCESS)
    {
        throw std::runtime_error(
            "Cannot read the registered Windows SDK root. Set DARKHEPHY_WINDOWS_SDK_ROOT.");
    }

    std::vector<wchar_t> path(bytes / sizeof(wchar_t));
    if (RegGetValueW(HKEY_LOCAL_MACHINE, key, value, flags, nullptr, path.data(), &bytes) != ERROR_SUCCESS)
    {
        throw std::runtime_error(
            "Cannot read the registered Windows SDK root. Set DARKHEPHY_WINDOWS_SDK_ROOT.");
    }

    return fs::path(path.data());
}

bool readable_file(const fs::path &path)
{
    if (!fs::is_regular_file(path))
    {
        return false;
    }

    if (!std::ifstream(path, std::ios::binary))
    {
        throw std::runtime_error("Cannot read " + utf8(path));
    }

    return true;
}

namespace
{
constexpr auto netfx_key = L"Microsoft\\Microsoft SDKs\\NETFXSDK";
constexpr auto netfx_version = "4.8";
constexpr std::array<std::string_view, 3> preferred_netfx{"4.6.2", "4.6.1", "4.6"};
constexpr auto netfx_detection_header = "Include/um/mscoree.h";
constexpr auto netfx_remedy = "Install the Microsoft .NET Framework 4.8 Developer Pack or restore a "
                              "compatible registered .NET Framework SDK.";

using NetFxVersion = std::array<int, 4>;

std::optional<NetFxVersion> netfx_registry_version(std::string_view name)
{
    // System.Version distinguishes an omitted build or revision from an explicit zero.
    NetFxVersion version{-1, -1, -1, -1};
    for (size_t index = 0; index < version.size(); ++index)
    {
        const auto dot = name.find('.');
        auto part = name.substr(0, dot);
        constexpr std::string_view whitespace = " \t\n\v\f\r";
        const auto first = part.find_first_not_of(whitespace);
        if (first == std::string_view::npos)
        {
            return {};
        }

        part = part.substr(first, part.find_last_not_of(whitespace) - first + 1);
        if (part.starts_with('+'))
        {
            part.remove_prefix(1);
            if (part.starts_with('-'))
            {
                return {};
            }
        }

        const auto [end, error] = std::from_chars(part.data(), part.data() + part.size(), version[index]);
        if (error != std::errc{} || end != part.data() + part.size() || version[index] < 0)
        {
            return {};
        }

        if (dot == std::string_view::npos)
        {
            return index > 0 ? std::optional{version} : std::nullopt;
        }

        name.remove_prefix(dot + 1);
    }

    return {};
}

Version normalized_netfx_version(const NetFxVersion &version)
{
    return {static_cast<unsigned>(version[0]), static_cast<unsigned>(version[1]),
            static_cast<unsigned>(std::max(0, version[2])), static_cast<unsigned>(std::max(0, version[3]))};
}

Observation selected_netfx(std::string_view version, const unreal_detail::NetFxRegistration &registration)
{
    const auto &root = registration.root;
    const auto detected = normalized_netfx_version(*netfx_registry_version(version));
    auto evidence = "Selected .NET Framework SDK " + std::string(version) + " via " +
                    std::string(registration.location) + " at " + utf8(root) + ".";
    if (!root.is_absolute())
    {
        return {ObservationState::undetectable, detected,
                evidence + " Correct the relative SDK path before running UnrealBuildTool."};
    }

    constexpr std::array files{netfx_detection_header, "Include/um/metahost.h", "Lib/um/x64/mscoree.lib"};
    for (const auto *file : files)
    {
        const auto path = root / file;
        if (!readable_file(path) || fs::file_size(path) == 0)
        {
            return {ObservationState::undetectable, detected,
                    evidence + " Repair the selected SDK or correct its selection. Missing or empty " +
                        utf8(path) + "."};
        }
    }

    return {ObservationState::present, detected, std::move(evidence)};
}

struct NetFxRegistryRoot
{
    HKEY hive;
    const wchar_t *prefix;
    std::string_view location;
};

bool absent_registry_value(LSTATUS status)
{
    return status == ERROR_FILE_NOT_FOUND || status == ERROR_PATH_NOT_FOUND;
}

std::optional<unreal_detail::NetFxRegistration> netfx_registration(std::span<const NetFxRegistryRoot> roots,
                                                                   std::string_view version)
{
    for (const auto &root : roots)
    {
        const auto key =
            std::wstring(root.prefix) + netfx_key + L"\\" + std::wstring(version.begin(), version.end());
        const auto read = [&](void *buffer, DWORD &bytes) {
            return RegGetValueW(root.hive, key.c_str(), L"KitsInstallationFolder",
                                RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, buffer,
                                &bytes);
        };
        DWORD bytes{};
        const auto status = read(nullptr, bytes);
        if (absent_registry_value(status) || status == ERROR_UNSUPPORTED_TYPE)
        {
            continue;
        }

        std::vector<wchar_t> value(bytes / sizeof(wchar_t) + 1);
        if (status != ERROR_SUCCESS || read(value.data(), bytes) != ERROR_SUCCESS)
        {
            throw std::runtime_error("Cannot read the .NET Framework SDK registration in " +
                                     std::string(root.location));
        }

        if (value.front() != L'\0')
        {
            return unreal_detail::NetFxRegistration{value.data(), root.location};
        }
    }

    return {};
}

std::vector<std::string> netfx_subkeys(std::span<const NetFxRegistryRoot> roots)
{
    std::vector<std::string> versions;
    for (const auto &root : roots)
    {
        const auto path = std::wstring(root.prefix) + netfx_key;
        HKEY opened{};
        const auto status = RegOpenKeyExW(root.hive, path.c_str(), 0, KEY_READ | KEY_WOW64_64KEY, &opened);
        if (absent_registry_value(status))
        {
            continue;
        }

        if (status != ERROR_SUCCESS)
        {
            throw std::runtime_error("Cannot enumerate .NET Framework SDK registrations in " +
                                     std::string(root.location));
        }

        const std::unique_ptr<std::remove_pointer_t<HKEY>, decltype(&RegCloseKey)> key(opened, RegCloseKey);
        constexpr DWORD max_key_name = 255;
        for (DWORD index = 0;; ++index)
        {
            std::array<wchar_t, max_key_name + 1> name{};
            auto size = static_cast<DWORD>(name.size());
            const auto enumerated =
                RegEnumKeyExW(key.get(), index, name.data(), &size, nullptr, nullptr, nullptr, nullptr);
            if (enumerated == ERROR_NO_MORE_ITEMS)
            {
                break;
            }

            if (enumerated != ERROR_SUCCESS)
            {
                throw std::runtime_error("Cannot enumerate .NET Framework SDK registrations in " +
                                         std::string(root.location));
            }

            versions.push_back(utf8(fs::path(std::wstring_view(name.data(), size))));
        }
    }

    return versions;
}

} // namespace

Observation netfx_sdk_observation(UnrealSourceProbeScope scope)
{
    const std::array machine{
        NetFxRegistryRoot{HKEY_LOCAL_MACHINE, L"SOFTWARE\\", "HKLM 64-bit registry"},
        NetFxRegistryRoot{HKEY_LOCAL_MACHINE, L"SOFTWARE\\Wow6432Node\\", "HKLM 32-bit registry"},
    };
    const std::array worker{
        NetFxRegistryRoot{HKEY_CURRENT_USER, L"SOFTWARE\\", "HKCU registry"},
        machine[0],
        NetFxRegistryRoot{HKEY_CURRENT_USER, L"SOFTWARE\\Wow6432Node\\", "HKCU Wow6432Node registry"},
        machine[1],
    };
    const bool handoff = scope == UnrealSourceProbeScope::MachineHandoff;
    using RegistryRoots = std::span<const NetFxRegistryRoot>;
    const auto roots = handoff ? RegistryRoots(machine) : RegistryRoots(worker);
    const unreal_detail::NetFxRegistry registry{
        [&] { return netfx_subkeys(roots); },
        [&](auto version) { return netfx_registration(roots, version); }};
    return unreal_detail::inspect_netfx_sdk(handoff ? fs::path{} : host_path(L"UE_SDKS_ROOT"), registry);
}

std::optional<Version> binary_version(const fs::path &path, VersionResource resource)
{
    DWORD unused{};
    const auto size = GetFileVersionInfoSizeW(path.c_str(), &unused);
    if (size != 0)
    {
        std::vector<char> buffer(size);
        if (GetFileVersionInfoW(path.c_str(), 0, size, buffer.data()))
        {
            void *data{};
            UINT length{};
            if (VerQueryValueW(buffer.data(), L"\\", &data, &length) && length >= sizeof(VS_FIXEDFILEINFO))
            {
                const auto *info = static_cast<const VS_FIXEDFILEINFO *>(data);
                const auto product = resource == VersionResource::Product;
                const auto high = product ? info->dwProductVersionMS : info->dwFileVersionMS;
                const auto low = product ? info->dwProductVersionLS : info->dwFileVersionLS;
                return Version{HIWORD(high), LOWORD(high), HIWORD(low), LOWORD(low)};
            }
        }
    }

    return std::nullopt;
}

Observation visual_cpp_runtime(const fs::path &binaries)
{
    constexpr std::array runtime_files{"vcruntime140.dll", "vcruntime140_1.dll", "msvcp140.dll"};
    const auto complete = [&](const fs::path &directory) {
        return std::ranges::all_of(runtime_files, [&](const auto *file) {
            const auto path = directory / file;
            return readable_file(path) && fs::file_size(path) != 0;
        });
    };
    if (complete(binaries))
    {
        return {ObservationState::present, binary_version(binaries / runtime_files.front()),
                "App-local VC++ runtime files at " + utf8(binaries)};
    }

    std::array<wchar_t, MAX_PATH> system{};
    const auto count = GetSystemDirectoryW(system.data(), static_cast<UINT>(system.size()));
    if (count == 0 || count >= system.size())
    {
        return {ObservationState::undetectable,
                {},
                "Cannot locate the x64 Windows system directory. Verify the VC++ v14 x64 Redistributable."};
    }

    const fs::path directory(system.data());
    if (complete(directory))
    {
        return {ObservationState::present, binary_version(directory / runtime_files.front()),
                "VC++ runtime files at " + utf8(directory)};
    }

    return {ObservationState::missing, {}, "Install the VC++ v14 x64 Redistributable for the editor."};
}

} // namespace unreal_discovery

environment::Observation unreal_detail::inspect_netfx_sdk(const fs::path &auto_sdk,
                                                          const NetFxRegistry &registry)
{
    using namespace unreal_discovery;
    if (!auto_sdk.empty())
    {
        if (!auto_sdk.is_absolute())
        {
            return {ObservationState::undetectable, {}, "Use an absolute UE_SDKS_ROOT for AutoSDK."};
        }

        const auto sdk_root = auto_sdk / "HostWin64/Win64/Windows Kits/NETFXSDK";
        for (const auto version : preferred_netfx)
        {
            const auto candidate = sdk_root / version;
            if (fs::is_regular_file(candidate / netfx_detection_header))
            {
                return selected_netfx(version, {candidate, "AutoSDK"});
            }
        }
    }

    for (const auto version : preferred_netfx)
    {
        if (const auto registration = registry.registration(version))
        {
            return selected_netfx(version, *registration);
        }
    }

    std::optional<NetFxVersion> highest;
    std::string highest_name;
    for (const auto &name : registry.versions())
    {
        if (const auto version = netfx_registry_version(name); version && (!highest || *version > *highest))
        {
            highest = version;
            highest_name = name;
        }
    }

    if (highest)
    {
        if (const auto registration = registry.registration(highest_name))
        {
            return selected_netfx(highest_name, *registration);
        }

        if (highest_name != netfx_version && *highest >= *netfx_registry_version(netfx_version))
        {
            return {ObservationState::undetectable, normalized_netfx_version(*highest),
                    "The highest .NET Framework SDK registry key " + highest_name +
                        " has no usable KitsInstallationFolder and can shadow the managed 4.8 SDK. "
                        "Correct the registration before retrying."};
        }
    }

    return {ObservationState::missing, {}, netfx_remedy};
}

UnrealEnvironmentPlatform current_unreal_environment_platform()
{
    USHORT process{}, native{};
    if (IsWow64Process2(GetCurrentProcess(), &process, &native))
    {
        if (native == IMAGE_FILE_MACHINE_ARM64)
        {
            return UnrealEnvironmentPlatform::WindowsArm64;
        }

        if (native == IMAGE_FILE_MACHINE_AMD64 && process == IMAGE_FILE_MACHINE_UNKNOWN)
        {
            return UnrealEnvironmentPlatform::Win64;
        }
    }

    return UnrealEnvironmentPlatform::Unknown;
}

} // namespace dh
#endif
