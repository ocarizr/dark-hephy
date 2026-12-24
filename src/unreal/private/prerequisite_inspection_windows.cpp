#include "adapter_internals.hpp"
#include "discovery_internals.hpp"
#include "windows_prerequisites.hpp"
#include <algorithm>
#include <array>
#include <platform_contracts/paths.hpp>

namespace dh
{
namespace fs = std::filesystem;

namespace
{
using namespace unreal_discovery;
using namespace unreal_requirements;
using environment::Observation;
using environment::ObservationState;
using environment::RequirementKind;
using environment::Version;
using environment::VersionConstraint;

constexpr auto include_directory = "Include";

Observation engine_file(const fs::path &path)
{
    auto available = readable_file(path);
    if (auto *error = available.error_if())
    {
        return {ObservationState::undetectable, {}, std::move(error->message)};
    }

    if (!*available.value_if())
    {
        return {ObservationState::missing,
                {},
                "Restore " + diagnostic_path(path) + " from the selected Unreal installation"};
    }

    const auto version = binary_version(path);
    return {ObservationState::present, version,
            version ? diagnostic_path(path) : "Version resource unavailable at " + diagnostic_path(path)};
}

Observation bundled_dotnet(const fs::path &root, UnrealDotnetScope scope)
{
    auto observed = unreal_detail::bundled_dotnet_hosts(root, HostTarget::Windows);
    if (auto *error = observed.error_if())
    {
        return {ObservationState::undetectable, {}, std::move(error->message)};
    }

    const auto &hosts = *observed.value_if();

    if (hosts.empty())
    {
        return {ObservationState::missing,
                {},
                "Restore bundled x64 .NET under " +
                    diagnostic_path(root / "Engine/Binaries/ThirdParty/DotNet")};
    }

    if (hosts.size() != 1)
    {
        return {ObservationState::undetectable,
                {},
                "Multiple bundled x64 .NET hosts under " +
                    diagnostic_path(root / "Engine/Binaries/ThirdParty/DotNet")};
    }

    if (scope == UnrealDotnetScope::Host)
    {
        return engine_file(hosts.front());
    }

    auto available = readable_file(hosts.front());
    if (auto *error = available.error_if())
    {
        return {ObservationState::undetectable, {}, std::move(error->message)};
    }

    if (!*available.value_if())
    {
        return {ObservationState::missing, {}, "Restore " + diagnostic_path(hosts.front())};
    }

    const auto sdk = hosts.front().parent_path() / "sdk";
    auto candidates = directories(sdk);
    if (auto *error = candidates.error_if())
    {
        return {ObservationState::undetectable, {}, std::move(error->message)};
    }

    std::vector<fs::path> versions;
    for (const auto &entry : *candidates.value_if())
    {
        auto runtime = readable_file(entry / "dotnet.dll");
        if (auto *error = runtime.error_if())
        {
            return {ObservationState::undetectable, {}, std::move(error->message)};
        }

        if (*runtime.value_if())
        {
            versions.push_back(entry);
        }
    }

    if (versions.empty())
    {
        return {ObservationState::missing, {}, "Restore the bundled .NET SDK under " + diagnostic_path(sdk)};
    }

    if (versions.size() != 1)
    {
        return {
            ObservationState::undetectable, {}, "Multiple bundled .NET SDKs under " + diagnostic_path(sdk)};
    }

    const auto version = environment::parse_version(diagnostic_path(versions.front().filename()));
    if (!version)
    {
        return {ObservationState::undetectable,
                {},
                "Unrecognized .NET SDK version at " + diagnostic_path(versions.front())};
    }

    return {ObservationState::present, version, diagnostic_path(versions.front())};
}

Result<bool> complete_msvc(const fs::path &directory)
{
    constexpr std::array components{"bin/Hostx64/x64/cl.exe", "bin/Hostx64/x64/link.exe",
                                    "include/vcruntime.h", "lib/x64/libcmt.lib"};
    return readable_files(directory, components);
}

Result<bool> complete_windows_sdk(const fs::path &include)
{
    const auto root = include.parent_path().parent_path();
    const auto version = include.filename();
    const std::array files{include / "um/Windows.h",
                           include / "ucrt/corecrt.h",
                           include / "shared/sdkddkver.h",
                           root / "Lib" / version / "um/x64/kernel32.lib",
                           root / "Lib" / version / "ucrt/x64/libucrt.lib",
                           root / "bin" / version / "x64/rc.exe"};
    for (const auto &file : files)
    {
        auto found = readable_file(file);
        if (!found || !*found.value_if())
        {
            return found;
        }
    }

    return Result<bool>::success(true);
}

std::optional<Version> directory_version(const fs::path &candidate)
{
    return environment::parse_version(diagnostic_path(candidate.filename()));
}

bool prefer_version(const VersionConstraint &required, Version candidate, std::optional<Version> detected)
{
    if (!detected)
    {
        return true;
    }

    const auto candidate_acceptable = required.accepts(candidate);
    const auto current_acceptable = required.accepts(*detected);
    return candidate_acceptable == current_acceptable ? candidate > *detected : candidate_acceptable;
}

Observation observe_versioned_directories(
    std::span<const fs::path> roots, const VersionConstraint &required,
    Result<bool> (*complete)(const fs::path &), std::string_view guidance,
    std::optional<Version> (*read_version)(const fs::path &) = directory_version)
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

        auto candidates = directories(root);
        if (auto *error = candidates.error_if())
        {
            return {ObservationState::undetectable, {}, std::move(error->message)};
        }

        for (const auto &candidate : *candidates.value_if())
        {
            auto installed = complete(candidate);
            if (auto *error = installed.error_if())
            {
                return {ObservationState::undetectable, {}, std::move(error->message)};
            }

            if (!*installed.value_if())
            {
                continue;
            }

            const auto version = read_version(candidate);
            if (!version)
            {
                unknown_version = true;
                continue;
            }

            if (prefer_version(required, *version, detected))
            {
                detected = version;
                location = candidate;
            }
        }
    }

    if (detected && (required.accepts(*detected) || !unknown_version))
    {
        return {ObservationState::present, detected,
                required.accepts(*detected) ? diagnostic_path(location)
                                            : diagnostic_path(location) + ". " + std::string(guidance)};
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
    auto available = readable_file(path, true);
    if (auto *error = available.error_if())
    {
        return {ObservationState::undetectable, {}, std::move(error->message)};
    }

    if (!*available.value_if())
    {
        return {
            ObservationState::missing, {}, std::string(remedy) + " Verify " + diagnostic_path(path) + "."};
    }

    return {ObservationState::present, binary_version(path), diagnostic_path(path)};
}

Observation source_framework(const UnrealEngineLifecycle &engine, const VersionConstraint &required,
                             std::string_view framework, Result<bool> (*complete)(const fs::path &))
{
    auto observed = unreal_detail::bundled_dotnet_hosts(engine.root, HostTarget::Windows);
    if (auto *error = observed.error_if())
    {
        return {ObservationState::undetectable, {}, std::move(error->message)};
    }

    const auto &hosts = *observed.value_if();
    if (hosts.size() != 1)
    {
        return {hosts.empty() ? ObservationState::missing : ObservationState::undetectable,
                {},
                "Restore a single bundled x64 .NET host with its shared frameworks using Epic's source "
                "dependencies."};
    }

    const std::array roots{hosts.front().parent_path() / "shared" / framework};
    return observe_versioned_directories(roots, required, complete,
                                         "Restore the bundled .NET 10 framework under " +
                                             diagnostic_path(roots[0]) +
                                             " using Epic's source dependencies.");
}

std::optional<Observation> checkout_tool(const fs::path &root, const fs::path &binaries,
                                         std::string_view name)
{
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
    if (const auto match = std::ranges::find(files, name, &CheckoutFile::name); match != std::end(files))
    {
        return source_file(match->path, match->remedy);
    }

    return std::nullopt;
}

std::optional<Observation> source_runtime(const UnrealEngineLifecycle &engine, const fs::path &binaries,
                                          std::string_view name, const VersionConstraint &required)
{
    if (name == unreal_vc_runtime)
    {
        return visual_cpp_runtime(binaries);
    }

    if (name == unreal_dotnet_runtime)
    {
        return source_framework(engine, required, "Microsoft.NETCore.App", [](const fs::path &path) {
            const std::array components{"coreclr.dll", "hostpolicy.dll", "System.Private.CoreLib.dll"};
            return readable_files(path, components);
        });
    }

    if (name == unreal_dotnet_desktop)
    {
        return source_framework(engine, required, "Microsoft.WindowsDesktop.App", [](const fs::path &path) {
            const std::array components{"PresentationFramework.dll", "System.Windows.Forms.dll"};
            return readable_files(path, components);
        });
    }

    return std::nullopt;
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
        if (auto runtime = source_runtime(engine, binaries, id.name, required))
        {
            return std::move(*runtime);
        }
    }

    if (id.kind == RequirementKind::tool)
    {
        if (id.name == msvc)
        {
            auto roots = toolchain_roots();
            if (auto *error = roots.error_if())
            {
                return {ObservationState::undetectable, {}, std::move(error->message)};
            }

            return observe_versioned_directories(
                *roots.value_if(), required, complete_msvc,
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
            auto scripts = unreal_detail::automation_scripts_available(automation);
            if (auto *error = scripts.error_if())
            {
                return {ObservationState::undetectable, {}, std::move(error->message)};
            }

            if (!*scripts.value_if())
            {
                return {ObservationState::missing,
                        {},
                        "Build AutomationTool with Epic's RunUAT.bat -List. Verify the core and Win64 "
                        "automation script assemblies."};
            }

            return {ObservationState::present,
                    {},
                    diagnostic_path(automation.parent_path() / "AutomationScripts")};
        }

        if (auto observation = checkout_tool(root, binaries, id.name))
        {
            return *observation;
        }
    }

    return observe_unreal_requirement(root, id, required);
}
} // namespace

environment::Observation observe_unreal_requirement(const fs::path &root,
                                                    const environment::RequirementId &id,
                                                    const environment::VersionConstraint &required,
                                                    UnrealDotnetScope dotnet_scope)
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
            auto roots = toolchain_roots();
            if (auto *error = roots.error_if())
            {
                return {ObservationState::undetectable, {}, std::move(error->message)};
            }

            return observe_versioned_directories(*roots.value_if(), required, complete_msvc,
                                                 "Use the required x64 MSVC family or set "
                                                 "DARKHEPHY_MSVC_ROOT to its VC/Tools/MSVC directory.");
        }
    }

    if (id.kind == RequirementKind::sdk && id.name == windows_sdk)
    {
        auto sdk = windows_sdk_root();
        if (auto *error = sdk.error_if())
        {
            return {ObservationState::undetectable, {}, std::move(error->message)};
        }

        std::vector<fs::path> roots;
        if (!sdk.value_if()->empty())
        {
            roots.push_back(*sdk.value_if() / include_directory);
        }

        return observe_versioned_directories(
            roots, required, complete_windows_sdk,
            "Use the required x64 Windows SDK or set DARKHEPHY_WINDOWS_SDK_ROOT to its Windows Kits/10 "
            "directory.");
    }

    return {ObservationState::undetectable, {}, "No Unreal probe is defined for this requirement"};
}

environment::Observation observe_unreal_source_requirement(const UnrealEngineLifecycle &engine,
                                                           const environment::RequirementId &id,
                                                           const environment::VersionConstraint &required,
                                                           UnrealSourceProbeScope scope)
{
    const bool machine = unreal_source_machine_component(id).has_value();
    auto observed = source_observation(engine, id, required, scope);
    observed.detail.insert(0, machine ? "Machine prerequisite. " : "Checkout prerequisite. ");
    return observed;
}
} // namespace dh
