#include "unreal_environment.hpp"
#include <algorithm>
#include <stdexcept>

namespace dh
{
namespace
{
using environment::Recipe;
using environment::RecipeId;
using environment::RequirementKind;
using environment::Version;
using environment::VersionConstraint;

constexpr unsigned recipe_version = 1;
constexpr auto launcher = UnrealDistribution::EpicLauncher;
constexpr auto win64 = UnrealEnvironmentPlatform::Win64;

using namespace unreal_requirements;

constexpr Version qualified_windows_sdk{10, 0, 26100, 0};
constexpr Version msvc_14_52_family{14, 52, 36815};
constexpr Version msvc_14_50_family{14, 50, 35717};
constexpr Version bundled_dotnet_6{6, 0, 302};
constexpr Version bundled_dotnet_8{8, 0, 300};

struct QualifiedBuild
{
    QualifiedUnrealBuild build;
    UnrealBuildIdentity identity;
    Version msvc_family;
    std::optional<Version> dotnet_bundle;
};

// Compiler families come from the AUD-02 UBT configuration and toolset directory pins.
constexpr QualifiedBuild qualified_builds[]{
    {QualifiedUnrealBuild::ue53,
     {launcher, {5, 3, 2}, 29314046, "27405482"},
     {14, 36, 32532},
     bundled_dotnet_6},
    {QualifiedUnrealBuild::ue54,
     {launcher, {5, 4, 4}, 35576357, "33043543"},
     {14, 38, 33130},
     bundled_dotnet_6},
    {QualifiedUnrealBuild::ue55,
     {launcher, {5, 5, 4}, 40574608, "37670630"},
     msvc_14_52_family,
     bundled_dotnet_8},
    {QualifiedUnrealBuild::ue56,
     {launcher, {5, 6, 1}, 44394996, "43139311"},
     msvc_14_52_family,
     bundled_dotnet_8},
    {QualifiedUnrealBuild::ue57,
     {launcher, {5, 7, 4}, 51494982, "47537391"},
     {14, 44, 35207},
     Version{8, 0, 412}},
    {QualifiedUnrealBuild::ue58, {launcher, {5, 8, 4}, 58902052, "55116800"}, msvc_14_50_family, {}},
    {QualifiedUnrealBuild::ue59_preview2,
     {launcher, {5, 9, 0}, 60738873, "60738873", 2},
     msvc_14_50_family,
     {}},
};

std::string_view platform_name(UnrealEnvironmentPlatform platform)
{
    switch (platform)
    {
    case UnrealEnvironmentPlatform::Win64:
        return "Win64";
    case UnrealEnvironmentPlatform::WindowsArm64:
        return "Windows ARM64";
    case UnrealEnvironmentPlatform::Linux:
        return "Linux";
    case UnrealEnvironmentPlatform::MacOS:
        return "macOS";
    case UnrealEnvironmentPlatform::Unknown:
        break;
    }

    return "unknown";
}

std::string_view distribution_name(UnrealDistribution distribution)
{
    switch (distribution)
    {
    case UnrealDistribution::EpicLauncher:
        return "Epic Launcher";
    case UnrealDistribution::Source:
        return "source";
    case UnrealDistribution::Unknown:
        break;
    }

    return "unknown distribution";
}

std::string describe(const UnrealBuildIdentity &build)
{
    const auto &version = build.version;
    auto label = std::string(distribution_name(build.distribution)) + " Unreal " +
                 std::to_string(version.major) + "." + std::to_string(version.minor) + "." +
                 std::to_string(version.patch);
    if (version.revision != 0)
    {
        label += "." + std::to_string(version.revision);
    }

    if (build.preview)
    {
        label += " Preview " + std::to_string(*build.preview);
    }

    const auto build_id = build.build_id.empty() ? std::string_view{"missing"} : build.build_id;
    return label + " CL " + std::to_string(build.changelist) + " / BuildId " + std::string(build_id);
}

Recipe default_recipe(const QualifiedBuild &build, std::span<const Capability> capabilities)
{
    bool needs_editor = false;
    bool needs_toolchain = false;
    bool needs_package = false;
    for (auto capability : capabilities)
    {
        switch (capability)
        {
        case Capability::AssetValidation:
        case Capability::AutomationTests:
            needs_editor = true;
            break;
        case Capability::EditorBuild:
            needs_toolchain = true;
            break;
        case Capability::DevelopmentPackage:
        case Capability::PackageSceneSelection:
        case Capability::PackageBootScene:
        case Capability::StrictPackage:
            needs_package = true;
            break;
        }
    }

    Recipe result{{std::string(engine_default_environment)}, {}, {}, {}, {}};
    if (needs_editor || needs_package)
    {
        result.requirements.push_back({{RequirementKind::tool, unreal_editor}, {}});
    }

    if (needs_toolchain || needs_package)
    {
        const auto dotnet =
            build.dotnet_bundle ? VersionConstraint::exact(*build.dotnet_bundle) : VersionConstraint{};
        result.requirements.push_back({{RequirementKind::tool, unreal_automation_tool}, {}});
        result.requirements.push_back({{RequirementKind::tool, unreal_dotnet}, dotnet});
        result.requirements.push_back(
            {{RequirementKind::tool, msvc}, VersionConstraint::exact(build.msvc_family)});
        result.requirements.push_back(
            {{RequirementKind::sdk, windows_sdk}, VersionConstraint::exact(qualified_windows_sdk)});
    }

    if (needs_package)
    {
        result.requirements.push_back({{RequirementKind::tool, unreal_pak}, {}});
    }

    return result;
}
} // namespace

UnrealBuildIdentity qualified_unreal_identity(QualifiedUnrealBuild build)
{
    const auto found = std::ranges::find(qualified_builds, build, &QualifiedBuild::build);
    if (found == std::end(qualified_builds))
    {
        throw std::logic_error("Unknown qualified Unreal build");
    }

    return found->identity;
}

bool uses_engine_environment(std::span<const environment::Recipe> catalog, std::string_view selected)
{
    // The definition has already validated missing parents and cycles.
    while (selected != engine_default_environment)
    {
        const auto found =
            std::ranges::find_if(catalog, [&](const auto &recipe) { return recipe.id.name == selected; });
        if (found == catalog.end() || !found->parent)
        {
            return false;
        }

        selected = found->parent->name;
    }

    return true;
}

#ifndef _WIN32
UnrealEnvironmentPlatform current_unreal_environment_platform()
{
#if defined(__APPLE__)
    return UnrealEnvironmentPlatform::MacOS;
#elif defined(__linux__)
    return UnrealEnvironmentPlatform::Linux;
#else
    return UnrealEnvironmentPlatform::Unknown;
#endif
}

UnrealBuildIdentity identify_unreal_environment(const std::filesystem::path &)
{
    throw std::runtime_error("Unreal engine.default requires a Windows x64 host and Win64 target");
}

environment::Observation observe_unreal_requirement(const std::filesystem::path &,
                                                    const environment::RequirementId &,
                                                    const environment::VersionConstraint &)
{
    return {environment::ObservationState::undetectable, {}, "Use a Windows x64 host"};
}
#endif

UnrealEnvironmentResolution resolve_unreal_environment(const UnrealBuildIdentity &build,
                                                       UnrealEnvironmentPlatform host,
                                                       UnrealEnvironmentPlatform target,
                                                       std::span<const Capability> capabilities,
                                                       std::span<const environment::Recipe> custom,
                                                       std::string_view selected)
{
    if (host != win64 || target != win64)
    {
        throw std::invalid_argument("Unreal engine.default has no recipe for host " +
                                    std::string(platform_name(host)) + " and target " +
                                    std::string(platform_name(target)) +
                                    ". Select a Windows x64 host and Win64 target.");
    }

    const auto qualified = std::ranges::find(qualified_builds, build, &QualifiedBuild::identity);
    if (qualified == std::end(qualified_builds))
    {
        throw std::invalid_argument(
            "Unreal engine.default has no qualified recipe for " + describe(build) +
            ". Select an exact Epic Launcher build from docs/unreal-package-qualification.md.");
    }

    std::vector<Recipe> catalog(custom.begin(), custom.end());
    catalog.push_back(default_recipe(*qualified, capabilities));
    const RecipeId root{std::string(selected)};
    return {recipe_version, environment::resolve(catalog, std::span(&root, 1))};
}
} // namespace dh
