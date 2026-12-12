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
                               const VersionConstraint &required)
{
    const auto &root = engine.root;
    const auto binaries = root / "Engine/Binaries/Win64";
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
                                                           const environment::VersionConstraint &required)
{
    const bool machine = id == environment::RequirementId{RequirementKind::tool, msvc} ||
                         id == environment::RequirementId{RequirementKind::sdk, windows_sdk} ||
                         id == environment::RequirementId{RequirementKind::runtime, unreal_vc_runtime};
    Observation observed{ObservationState::undetectable, {}, {}};
    try
    {
        observed = source_observation(engine, id, required);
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
