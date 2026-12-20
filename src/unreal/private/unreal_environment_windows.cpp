#include "darkhephy/unreal/unreal_environment.hpp"

#ifdef _WIN32
#include "unreal_detail.hpp"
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
namespace
{
using namespace unreal_requirements;
using environment::Observation;
using environment::ObservationState;
using environment::RequirementKind;
using environment::Version;
using environment::VersionConstraint;
using unreal_detail::utf8;

constexpr auto toolchain_root_variable = L"DARKHEPHY_MSVC_ROOT";
constexpr auto sdk_root_variable = L"DARKHEPHY_WINDOWS_SDK_ROOT";
constexpr auto msvc_layout = "VC/Tools/MSVC";
constexpr auto include_directory = "Include";

fs::path host_path(const wchar_t *variable)
{
    if (const auto *value = _wgetenv(variable))
    {
        return fs::path(value);
    }

    return {};
}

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

enum class VersionResource
{
    File,
    Product,
};

std::optional<Version> binary_version(const fs::path &path, VersionResource resource = VersionResource::File)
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

Observation engine_file(const fs::path &path)
{
    if (!readable_file(path))
    {
        return {ObservationState::missing,
                {},
                "Restore " + utf8(path) + " from the selected Unreal installation"};
    }

    const auto version = binary_version(path);
    return {ObservationState::present, version,
            version ? utf8(path) : "Version resource unavailable at " + utf8(path)};
}

Observation bundled_dotnet(const fs::path &root, UnrealDotnetScope scope)
{
    const auto hosts = unreal_detail::bundled_dotnet_hosts(root, HostTarget::Windows);

    if (hosts.empty())
    {
        return {ObservationState::missing,
                {},
                "Restore bundled x64 .NET under " + utf8(root / "Engine/Binaries/ThirdParty/DotNet")};
    }

    if (hosts.size() != 1)
    {
        return {ObservationState::undetectable,
                {},
                "Multiple bundled x64 .NET hosts under " + utf8(root / "Engine/Binaries/ThirdParty/DotNet")};
    }

    if (scope == UnrealDotnetScope::Host)
    {
        return engine_file(hosts.front());
    }

    if (!readable_file(hosts.front()))
    {
        return {ObservationState::missing, {}, "Restore " + utf8(hosts.front())};
    }

    const auto sdk = hosts.front().parent_path() / "sdk";
    std::vector<fs::path> versions;
    for (const auto &entry : directories(sdk))
    {
        if (readable_file(entry / "dotnet.dll"))
        {
            versions.push_back(entry);
        }
    }

    if (versions.empty())
    {
        return {ObservationState::missing, {}, "Restore the bundled .NET SDK under " + utf8(sdk)};
    }

    if (versions.size() != 1)
    {
        return {ObservationState::undetectable, {}, "Multiple bundled .NET SDKs under " + utf8(sdk)};
    }

    const auto version = environment::parse_version(utf8(versions.front().filename()));
    if (!version)
    {
        return {
            ObservationState::undetectable, {}, "Unrecognized .NET SDK version at " + utf8(versions.front())};
    }

    return {ObservationState::present, version, utf8(versions.front())};
}

bool complete_msvc(const fs::path &directory)
{
    constexpr std::array components{"bin/Hostx64/x64/cl.exe", "bin/Hostx64/x64/link.exe",
                                    "include/vcruntime.h", "lib/x64/libcmt.lib"};
    return std::ranges::all_of(components,
                               [&](const auto *component) { return readable_file(directory / component); });
}

bool complete_windows_sdk(const fs::path &include)
{
    const auto root = include.parent_path().parent_path();
    const auto version = include.filename();
    return readable_file(include / "um/Windows.h") && readable_file(include / "ucrt/corecrt.h") &&
           readable_file(include / "shared/sdkddkver.h") &&
           readable_file(root / "Lib" / version / "um/x64/kernel32.lib") &&
           readable_file(root / "Lib" / version / "ucrt/x64/libucrt.lib") &&
           readable_file(root / "bin" / version / "x64/rc.exe");
}

std::optional<Version> directory_version(const fs::path &candidate)
{
    return environment::parse_version(utf8(candidate.filename()));
}

Observation observe_versioned_directories(
    std::span<const fs::path> roots, const VersionConstraint &required, bool (*complete)(const fs::path &),
    std::string_view guidance, std::optional<Version> (*read_version)(const fs::path &) = directory_version)
{
    std::optional<Version> detected;
    fs::path location;
    bool unknown_version = false;
    for (const auto &root : roots)
    {
        if (!root.is_absolute())
        {
            return {ObservationState::undetectable, {}, "Use an absolute path. " + std::string(guidance)};
        }

        for (const auto &candidate : directories(root))
        {
            if (!complete(candidate))
            {
                continue;
            }

            const auto version = read_version(candidate);
            if (!version)
            {
                unknown_version = true;
                continue;
            }

            if (!detected || (required.accepts(*version) && !required.accepts(*detected)) ||
                (required.accepts(*version) == required.accepts(*detected) && *version > *detected))
            {
                detected = version;
                location = candidate;
            }
        }
    }

    if (detected && (required.accepts(*detected) || !unknown_version))
    {
        return {ObservationState::present, detected,
                required.accepts(*detected) ? utf8(location) : utf8(location) + ". " + std::string(guidance)};
    }

    return {unknown_version ? ObservationState::undetectable : ObservationState::missing, detected,
            (unknown_version ? "Unrecognized installed version. " : "No complete x64 installation found. ") +
                std::string(guidance)};
}

std::optional<Version> msvc_compiler_version(const fs::path &candidate)
{
    // Epic's UBT checks the product build number, which can differ from the toolset folder.
    auto version = binary_version(candidate / "bin/Hostx64/x64/cl.exe", VersionResource::Product);
    if (version && version->major != 0)
    {
        version->revision = 0;
        return version;
    }

    return {};
}

Observation source_file(const fs::path &path, std::string_view remedy)
{
    if (!readable_file(path) || fs::file_size(path) == 0)
    {
        return {ObservationState::missing, {}, std::string(remedy) + " Verify " + utf8(path) + "."};
    }

    return {ObservationState::present, binary_version(path), utf8(path)};
}

Observation source_framework(const UnrealEngineLifecycle &engine, const VersionConstraint &required,
                             std::string_view framework, bool (*complete)(const fs::path &))
{
    const auto hosts = unreal_detail::bundled_dotnet_hosts(engine.root, HostTarget::Windows);
    if (hosts.size() != 1)
    {
        return {hosts.empty() ? ObservationState::missing : ObservationState::undetectable,
                {},
                "Restore a single bundled x64 .NET host with its shared frameworks using Epic's source "
                "dependencies."};
    }

    const std::array roots{hosts.front().parent_path() / "shared" / framework};
    return observe_versioned_directories(roots, required, complete,
                                         "Restore the bundled .NET 10 framework under " + utf8(roots[0]) +
                                             " using Epic's source dependencies.");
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

Observation source_observation(const UnrealEngineLifecycle &engine, const environment::RequirementId &id,
                               const VersionConstraint &required, UnrealSourceProbeScope scope)
{
    const auto &root = engine.root;
    const auto binaries = root / "Engine/Binaries/Win64";
    if (id == environment::RequirementId{RequirementKind::sdk, netfx_sdk})
    {
        return netfx_sdk_observation(scope);
    }

    if (id.kind == RequirementKind::runtime)
    {
        if (id.name == unreal_vc_runtime)
        {
            return visual_cpp_runtime(binaries);
        }

        if (id.name == unreal_dotnet_runtime)
        {
            return source_framework(engine, required, "Microsoft.NETCore.App", [](const fs::path &path) {
                return readable_file(path / "coreclr.dll") && readable_file(path / "hostpolicy.dll") &&
                       readable_file(path / "System.Private.CoreLib.dll");
            });
        }

        if (id.name == unreal_dotnet_desktop)
        {
            return source_framework(engine, required, "Microsoft.WindowsDesktop.App",
                                    [](const fs::path &path) {
                                        return readable_file(path / "PresentationFramework.dll") &&
                                               readable_file(path / "System.Windows.Forms.dll");
                                    });
        }
    }

    if (id.kind == RequirementKind::tool)
    {
        if (id.name == msvc)
        {
            const auto roots = toolchain_roots();
            return observe_versioned_directories(
                roots, required, complete_msvc,
                "Use a serviced Visual Studio 2026 14.50 x64 toolset. For a custom layout, set "
                "DARKHEPHY_MSVC_ROOT to the VC/Tools/MSVC directory.",
                msvc_compiler_version);
        }

        if (id.name == unreal_dotnet)
        {
            auto observation = bundled_dotnet(root, UnrealDotnetScope::Sdk);
            if (observation.state != ObservationState::present ||
                (observation.version && !required.accepts(*observation.version)))
            {
                observation.detail +=
                    ". Restore one bundled x64 .NET 10 SDK using Epic's source dependencies.";
            }

            return observation;
        }

        if (id.name == unreal_automation_scripts)
        {
            const auto automation = unreal_detail::automation_tool_path(root);
            if (!unreal_detail::automation_scripts_available(automation))
            {
                return {ObservationState::missing,
                        {},
                        "Build AutomationTool with Epic's RunUAT.bat -List. Verify the core and Win64 "
                        "automation script assemblies."};
            }

            return {ObservationState::present, {}, utf8(automation.parent_path() / "AutomationScripts")};
        }

        struct CheckoutFile
        {
            std::string_view name;
            fs::path path;
            std::string_view remedy;
        };

        const CheckoutFile files[]{
            {unreal_source_dependencies,
             root / "Engine/Source/ThirdParty/zlib/1.3/lib/Win64/Release/zlibstatic.lib",
             "Fetch the Win64 checkout dependencies using Epic's GitDependencies."},
            {unreal_win64_platform,
             root / "Engine/Source/Programs/UnrealBuildTool/Platform/Windows/UEBuildWindows.cs",
             "Restore the tracked Win64 platform source for the selected revision."},
            {unreal_build_tool, unreal_detail::build_tool_path(root),
             "Build UnrealBuildTool using Epic's BuildUBT.bat."},
            {unreal_automation_tool, unreal_detail::automation_tool_path(root),
             "Build AutomationTool using Epic's RunUAT.bat -List."},
            {unreal_editor, unreal_detail::editor_command_path(root, HostTarget::Windows),
             "Build the Win64 Development UnrealEditor target."},
            {unreal_shader_compile_worker, binaries / "ShaderCompileWorker.exe",
             "Build the Win64 Development ShaderCompileWorker target."},
            {unreal_pak, binaries / "UnrealPak.exe", "Build the Win64 Development UnrealPak target."},
            {unreal_bootstrap_packaged_game, binaries / "BootstrapPackagedGame-Win64-Shipping.exe",
             "Build the Win64 Shipping BootstrapPackagedGame target."},
        };
        if (const auto match = std::ranges::find(files, id.name, &CheckoutFile::name);
            match != std::end(files))
        {
            return source_file(match->path, match->remedy);
        }
    }

    return observe_unreal_requirement(root, id, required);
}
} // namespace

Observation unreal_detail::inspect_netfx_sdk(const fs::path &auto_sdk, const NetFxRegistry &registry)
{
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

environment::Observation observe_unreal_requirement(const fs::path &root,
                                                    const environment::RequirementId &id,
                                                    const environment::VersionConstraint &required,
                                                    UnrealDotnetScope dotnet_scope)
{
    try
    {
        const auto binaries = root / "Engine/Binaries";
        if (id.kind == RequirementKind::tool)
        {
            if (id.name == unreal_editor)
            {
                return engine_file(unreal_detail::editor_command_path(root, HostTarget::Windows));
            }

            if (id.name == unreal_automation_tool)
            {
                return engine_file(unreal_detail::automation_tool_path(root));
            }

            if (id.name == unreal_pak)
            {
                return engine_file(binaries / "Win64/UnrealPak.exe");
            }

            if (id.name == unreal_dotnet)
            {
                return bundled_dotnet(root, dotnet_scope);
            }

            if (id.name == msvc)
            {
                const auto roots = toolchain_roots();
                return observe_versioned_directories(roots, required, complete_msvc,
                                                     "Use the required x64 MSVC family or set "
                                                     "DARKHEPHY_MSVC_ROOT to its VC/Tools/MSVC directory.");
            }
        }

        if (id.kind == RequirementKind::sdk && id.name == windows_sdk)
        {
            const auto sdk = windows_sdk_root();
            std::vector<fs::path> roots;
            if (!sdk.empty())
            {
                roots.push_back(sdk / include_directory);
            }

            return observe_versioned_directories(
                roots, required, complete_windows_sdk,
                "Use the required x64 Windows SDK or set DARKHEPHY_WINDOWS_SDK_ROOT to its Windows Kits/10 "
                "directory.");
        }
    }
    catch (const std::runtime_error &error)
    {
        return {ObservationState::undetectable, {}, error.what()};
    }

    return {ObservationState::undetectable, {}, "No Unreal probe is defined for this requirement"};
}

environment::Observation observe_unreal_source_requirement(const UnrealEngineLifecycle &engine,
                                                           const environment::RequirementId &id,
                                                           const environment::VersionConstraint &required,
                                                           UnrealSourceProbeScope scope)
{
    const bool machine = unreal_source_machine_component(id).has_value();
    Observation observed{ObservationState::undetectable, {}, {}};
    try
    {
        observed = source_observation(engine, id, required, scope);
    }
    catch (const std::runtime_error &error)
    {
        observed.detail = std::string(error.what()) + ". Check read access and retry doctor.";
    }

    observed.detail.insert(0, machine ? "Machine prerequisite. " : "Checkout prerequisite. ");
    return observed;
}
} // namespace dh
#endif
