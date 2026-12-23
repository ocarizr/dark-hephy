#include <result/throwing_boundary.hpp>
#include <unreal/environment.hpp>

#include "adapter_internals.hpp"
#include "windows_prerequisites.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cstdlib>
#include <fstream>
#include <platform_contracts/windows_observation.hpp>
#include <stdexcept>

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
    const auto folder = dh::legacy::value_or_throw(platform::registry_string(
        platform::RegistryHive::Machine, key, value, platform::RegistryString::Literal,
        "Cannot read the registered Windows SDK root. Set DARKHEPHY_WINDOWS_SDK_ROOT."));
    return folder ? fs::path(*folder) : fs::path{};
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
    platform::RegistryHive hive;
    const wchar_t *prefix;
    std::string_view location;
};

std::optional<unreal_detail::NetFxRegistration> netfx_registration(std::span<const NetFxRegistryRoot> roots,
                                                                   std::string_view version)
{
    for (const auto &root : roots)
    {
        const auto key =
            std::wstring(root.prefix) + netfx_key + L"\\" + std::wstring(version.begin(), version.end());
        const auto folder = dh::legacy::value_or_throw(platform::registry_string(
            root.hive, key, L"KitsInstallationFolder", platform::RegistryString::Expandable,
            "Cannot read the .NET Framework SDK registration in " + std::string(root.location)));
        if (folder && !folder->empty())
        {
            return unreal_detail::NetFxRegistration{*folder, root.location};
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
        const auto names = dh::legacy::value_or_throw(platform::registry_subkeys(
            root.hive, path,
            "Cannot enumerate .NET Framework SDK registrations in " + std::string(root.location)));
        for (const auto &name : names)
        {
            versions.push_back(utf8(fs::path(name)));
        }
    }

    return versions;
}

} // namespace

Observation netfx_sdk_observation(UnrealSourceProbeScope scope)
{
    const std::array machine{
        NetFxRegistryRoot{platform::RegistryHive::Machine, L"SOFTWARE\\", "HKLM 64-bit registry"},
        NetFxRegistryRoot{platform::RegistryHive::Machine, L"SOFTWARE\\Wow6432Node\\",
                          "HKLM 32-bit registry"},
    };
    const std::array worker{
        NetFxRegistryRoot{platform::RegistryHive::User, L"SOFTWARE\\", "HKCU registry"},
        machine[0],
        NetFxRegistryRoot{platform::RegistryHive::User, L"SOFTWARE\\Wow6432Node\\",
                          "HKCU Wow6432Node registry"},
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
    const auto version = platform::windows_binary_version(
        path, resource == VersionResource::File ? platform::BinaryVersionResource::File
                                                : platform::BinaryVersionResource::Product);
    if (version)
    {
        const auto &[major, minor, patch, revision] = *version;
        return Version{major, minor, patch, revision};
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

    const auto directory = platform::windows_system_directory();
    if (!directory)
    {
        return {ObservationState::undetectable,
                {},
                "Cannot locate the x64 Windows system directory. Verify the VC++ v14 x64 Redistributable."};
    }

    if (complete(*directory))
    {
        return {ObservationState::present, binary_version(*directory / runtime_files.front()),
                "VC++ runtime files at " + utf8(*directory)};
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
    switch (platform::windows_host())
    {
    case platform::WindowsHost::X64:
        return UnrealEnvironmentPlatform::Win64;
    case platform::WindowsHost::Arm64:
        return UnrealEnvironmentPlatform::WindowsArm64;
    case platform::WindowsHost::Unknown:
        return UnrealEnvironmentPlatform::Unknown;
    }

    return UnrealEnvironmentPlatform::Unknown;
}

} // namespace dh
