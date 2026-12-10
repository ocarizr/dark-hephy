#include "unreal_environment.hpp"

#ifdef _WIN32
#include "unreal_detail.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <stdexcept>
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

std::optional<Version> binary_version(const fs::path &path)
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
                return Version{HIWORD(info->dwFileVersionMS), LOWORD(info->dwFileVersionMS),
                               HIWORD(info->dwFileVersionLS), LOWORD(info->dwFileVersionLS)};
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

Observation observe_versioned_directories(std::span<const fs::path> roots, const VersionConstraint &required,
                                          bool (*complete)(const fs::path &), std::string_view guidance)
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

            const auto version = environment::parse_version(utf8(candidate.filename()));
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
} // namespace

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
} // namespace dh
#endif
