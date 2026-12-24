#include <unreal/environment.hpp>

#include "adapter_internals.hpp"
#include "discovery_internals.hpp"
#include "windows_prerequisites.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cstdlib>
#include <fstream>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/windows_observation.hpp>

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

Result<std::vector<fs::path>> directories(const fs::path &root)
{
    std::error_code status;
    std::vector<fs::path> result;
    if (fs::is_directory(root, status))
    {
        const fs::directory_iterator end;
        for (fs::directory_iterator it(root, status); it != end && !status; it.increment(status))
        {
            if (it->is_directory(status))
            {
                result.push_back(it->path());
            }

            if (status)
            {
                return Result<std::vector<fs::path>>::failure(
                    {ErrorCode::IoFailure,
                     "Cannot inspect folders at " + diagnostic_path(root) + ": " + status.message()});
            }
        }
    }

    if (status && status != std::errc::no_such_file_or_directory)
    {
        return Result<std::vector<fs::path>>::failure(
            {ErrorCode::IoFailure,
             "Cannot enumerate folders at " + diagnostic_path(root) + ": " + status.message()});
    }

    std::ranges::sort(result);
    return Result<std::vector<fs::path>>::success(std::move(result));
}

namespace
{
Result<void> add_installation_roots(const fs::path &programs, std::vector<fs::path> &roots)
{
    auto releases = directories(programs / "Microsoft Visual Studio");
    if (auto *error = releases.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    for (const auto &release : *releases.value_if())
    {
        auto editions = directories(release);
        if (auto *error = editions.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        for (const auto &edition : *editions.value_if())
        {
            roots.push_back(edition / msvc_layout);
        }
    }

    return Result<void>::success();
}
} // namespace

Result<std::vector<fs::path>> toolchain_roots()
{
    if (auto configured = host_path(toolchain_root_variable); !configured.empty())
    {
        return Result<std::vector<fs::path>>::success(std::vector<fs::path>{std::move(configured)});
    }

    std::vector<fs::path> roots;
    if (const auto active = host_path(L"VSINSTALLDIR"); active.is_absolute())
    {
        roots.push_back(active / msvc_layout);
    }

    for (const auto *variable : {L"ProgramFiles", L"ProgramFiles(x86)"})
    {
        const auto programs = host_path(variable);
        if (programs.is_absolute())
        {
            auto added = add_installation_roots(programs, roots);
            if (auto *error = added.error_if())
            {
                return Result<std::vector<fs::path>>::failure(std::move(*error));
            }
        }
    }

    return Result<std::vector<fs::path>>::success(std::move(roots));
}

Result<fs::path> windows_sdk_root()
{
    if (auto configured = host_path(sdk_root_variable); !configured.empty())
    {
        return Result<fs::path>::success(std::move(configured));
    }

    constexpr auto key = L"SOFTWARE\\Microsoft\\Windows Kits\\Installed Roots";
    constexpr auto value = L"KitsRoot10";
    auto folder = platform::registry_string(
        platform::RegistryHive::Machine, key, value, platform::RegistryString::Literal,
        "Cannot read the registered Windows SDK root. Set DARKHEPHY_WINDOWS_SDK_ROOT.");
    if (auto *error = folder.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    return Result<fs::path>::success(*folder.value_if() ? fs::path(**folder.value_if()) : fs::path{});
}

Result<bool> readable_file(const fs::path &path, bool nonempty)
{
    auto found =
        nonempty ? unreal_detail::unreal_nonempty_file(path) : unreal_detail::unreal_regular_file(path);
    if (!found || !*found.value_if())
    {
        return found;
    }

    if (!std::ifstream(path, std::ios::binary))
    {
        return Result<bool>::failure({ErrorCode::IoFailure, "Cannot read " + diagnostic_path(path)});
    }

    return Result<bool>::success(true);
}

Result<bool> readable_files(const fs::path &directory, std::span<const char *const> files, bool nonempty)
{
    for (const auto *file : files)
    {
        auto found = readable_file(directory / file, nonempty);
        if (!found || !*found.value_if())
        {
            return found;
        }
    }

    return Result<bool>::success(true);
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
                    std::string(registration.location) + " at " + diagnostic_path(root) + ".";
    if (!root.is_absolute())
    {
        return {ObservationState::undetectable, detected,
                evidence + " Correct the relative SDK path before running UnrealBuildTool."};
    }

    constexpr std::array files{netfx_detection_header, "Include/um/metahost.h", "Lib/um/x64/mscoree.lib"};
    for (const auto *file : files)
    {
        const auto path = root / file;
        auto found = readable_file(path, true);
        if (auto *error = found.error_if())
        {
            return {ObservationState::undetectable, detected, evidence + " " + error->message};
        }

        if (!*found.value_if())
        {
            return {ObservationState::undetectable, detected,
                    evidence + " Repair the selected SDK or correct its selection. Missing or empty " +
                        diagnostic_path(path) + "."};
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

Result<std::optional<unreal_detail::NetFxRegistration>> netfx_registration(
    std::span<const NetFxRegistryRoot> roots, std::string_view version)
{
    for (const auto &root : roots)
    {
        const auto key =
            std::wstring(root.prefix) + netfx_key + L"\\" + std::wstring(version.begin(), version.end());
        auto folder = platform::registry_string(
            root.hive, key, L"KitsInstallationFolder", platform::RegistryString::Expandable,
            "Cannot read the .NET Framework SDK registration in " + std::string(root.location));
        if (auto *error = folder.error_if())
        {
            return Result<std::optional<unreal_detail::NetFxRegistration>>::failure(std::move(*error));
        }

        if (*folder.value_if() && !(**folder.value_if()).empty())
        {
            return Result<std::optional<unreal_detail::NetFxRegistration>>::success(
                unreal_detail::NetFxRegistration{**folder.value_if(), root.location});
        }
    }

    return Result<std::optional<unreal_detail::NetFxRegistration>>::success(std::nullopt);
}

Result<std::vector<std::string>> netfx_subkeys(std::span<const NetFxRegistryRoot> roots)
{
    std::vector<std::string> versions;
    for (const auto &root : roots)
    {
        const auto path = std::wstring(root.prefix) + netfx_key;
        auto names = platform::registry_subkeys(root.hive, path,
                                                "Cannot enumerate .NET Framework SDK registrations in " +
                                                    std::string(root.location));
        if (auto *error = names.error_if())
        {
            return Result<std::vector<std::string>>::failure(std::move(*error));
        }

        for (const auto &name : *names.value_if())
        {
            auto text = platform::path_to_utf8(fs::path(name));
            if (auto *error = text.error_if())
            {
                return Result<std::vector<std::string>>::failure(std::move(*error));
            }

            versions.push_back(std::move(*text.value_if()));
        }
    }

    return Result<std::vector<std::string>>::success(std::move(versions));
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
    auto local = readable_files(binaries, runtime_files, true);
    if (auto *error = local.error_if())
    {
        return {ObservationState::undetectable, {}, std::move(error->message)};
    }

    if (*local.value_if())
    {
        return {ObservationState::present, binary_version(binaries / runtime_files.front()),
                "App-local VC++ runtime files at " + diagnostic_path(binaries)};
    }

    const auto directory = platform::windows_system_directory();
    if (!directory)
    {
        return {ObservationState::undetectable,
                {},
                "Cannot locate the x64 Windows system directory. Verify the VC++ v14 x64 Redistributable."};
    }

    auto system = readable_files(*directory, runtime_files, true);
    if (auto *error = system.error_if())
    {
        return {ObservationState::undetectable, {}, std::move(error->message)};
    }

    if (*system.value_if())
    {
        return {ObservationState::present, binary_version(*directory / runtime_files.front()),
                "VC++ runtime files at " + diagnostic_path(*directory)};
    }

    return {ObservationState::missing, {}, "Install the VC++ v14 x64 Redistributable for the editor."};
}

namespace
{
std::optional<Observation> inspect_netfx_autosdk(const fs::path &auto_sdk)
{
    if (!auto_sdk.empty())
    {
        if (!auto_sdk.is_absolute())
        {
            return Observation{
                ObservationState::undetectable, {}, "Use an absolute UE_SDKS_ROOT for AutoSDK."};
        }

        const auto sdk_root = auto_sdk / "HostWin64/Win64/Windows Kits/NETFXSDK";
        for (const auto version : preferred_netfx)
        {
            const auto candidate = sdk_root / version;
            auto found = unreal_detail::unreal_regular_file(candidate / netfx_detection_header);
            if (auto *error = found.error_if())
            {
                return Observation{ObservationState::undetectable, {}, std::move(error->message)};
            }

            if (*found.value_if())
            {
                return selected_netfx(version, {candidate, "AutoSDK"});
            }
        }
    }

    return std::nullopt;
}
} // namespace

} // namespace unreal_discovery

environment::Observation unreal_detail::inspect_netfx_sdk(const fs::path &auto_sdk,
                                                          const NetFxRegistry &registry)
{
    using namespace unreal_discovery;
    if (!registry.registration || !registry.versions)
    {
        return {ObservationState::undetectable, {}, "No .NET Framework SDK registry probe is configured"};
    }

    if (auto observed = inspect_netfx_autosdk(auto_sdk))
    {
        return std::move(*observed);
    }

    for (const auto version : preferred_netfx)
    {
        auto registration = registry.registration(version);
        if (auto *error = registration.error_if())
        {
            return {ObservationState::undetectable, {}, std::move(error->message)};
        }

        if (*registration.value_if())
        {
            return selected_netfx(version, **registration.value_if());
        }
    }

    std::optional<NetFxVersion> highest;
    std::string highest_name;
    auto versions = registry.versions();
    if (auto *error = versions.error_if())
    {
        return {ObservationState::undetectable, {}, std::move(error->message)};
    }

    for (const auto &name : *versions.value_if())
    {
        if (const auto version = netfx_registry_version(name); version && (!highest || *version > *highest))
        {
            highest = version;
            highest_name = name;
        }
    }

    if (highest)
    {
        auto registration = registry.registration(highest_name);
        if (auto *error = registration.error_if())
        {
            return {ObservationState::undetectable, {}, std::move(error->message)};
        }

        if (*registration.value_if())
        {
            return selected_netfx(highest_name, **registration.value_if());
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
