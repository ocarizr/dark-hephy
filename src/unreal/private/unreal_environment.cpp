#include "darkhephy/unreal/unreal_environment.hpp"
#include "darkhephy/unreal/unreal_targets.hpp"
#include "unreal_detail.hpp"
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

constexpr unsigned launcher_recipe_version = 2;
constexpr unsigned source_recipe_version = 2;
constexpr auto source = UnrealDistribution::Source;
constexpr UnrealBuildIdentity ue590_source{source, {5, 9, 0}, 0,
                                           "",     {},        {"3eff67728f3af055923319b71972e86b39cc77bd"}};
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
    {QualifiedUnrealBuild::ue59,
     {launcher, {5, 9, 0}, 61469031, "61469031"},
     msvc_14_50_family,
     Version{10, 0, 203}},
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

    if (build.distribution == source)
    {
        const auto revision =
            build.source_revision.hex.empty() ? "missing or ambiguous" : build.source_revision.hex;
        return label + " CL " + std::to_string(build.changelist) + " / Git revision " + std::string(revision);
    }

    const auto build_id = build.build_id.empty() ? std::string_view{"missing"} : build.build_id;
    return label + " CL " + std::to_string(build.changelist) + " / BuildId " + std::string(build_id);
}

enum class ToolScope
{
    None,
    Launch,
    Build,
    Package,
};

ToolScope tool_scope(std::span<const Capability> capabilities)
{
    auto scope = ToolScope::None;
    for (const auto capability : capabilities)
    {
        switch (capability)
        {
        case Capability::AssetValidation:
        case Capability::AutomationTests:
            scope = std::max(scope, ToolScope::Launch);
            break;
        case Capability::EditorBuild:
        case Capability::Compilation:
            scope = std::max(scope, ToolScope::Build);
            break;
        case Capability::Packaging:
        case Capability::PackageSceneSelection:
        case Capability::PackageBootScene:
        case Capability::StrictPackage:
        case Capability::PackageIoStore:
        case Capability::PackageContentPolicy:
            return ToolScope::Package;
        }
    }

    return scope;
}

Recipe default_recipe(const QualifiedBuild &build, ToolScope scope)
{
    const bool needs_toolchain = scope == ToolScope::Build || scope == ToolScope::Package;
    Recipe result{{std::string(environment::engine_default_recipe)}, {}, {}, {}, {}};
    if (scope != ToolScope::None)
    {
        const auto dotnet = needs_toolchain && build.dotnet_bundle
                                ? VersionConstraint::exact(*build.dotnet_bundle)
                                : VersionConstraint{};
        result.requirements.push_back({{RequirementKind::tool, unreal_editor}, {}});
        result.requirements.push_back({{RequirementKind::tool, unreal_automation_tool}, {}});
        result.requirements.push_back({{RequirementKind::tool, unreal_dotnet}, dotnet});
    }

    if (needs_toolchain)
    {
        result.requirements.push_back(
            {{RequirementKind::tool, msvc}, VersionConstraint::exact(build.msvc_family)});
        result.requirements.push_back(
            {{RequirementKind::sdk, windows_sdk}, VersionConstraint::exact(qualified_windows_sdk)});
    }

    if (scope == ToolScope::Package)
    {
        result.requirements.push_back({{RequirementKind::tool, unreal_pak}, {}});
    }

    return result;
}

Recipe source_recipe(std::span<const Capability> capabilities, bool builds_source_editor)
{
    // This recipe covers the serviced 14.50 line used by BLD-03D and UE-02.
    // Epic bans compiler builds through 14.50.35722, including in the qualified family directory.
    constexpr Version minimum_compiler{14, 50, 35723};
    constexpr Version maximum_compiler{14, 50, 99999};
    constexpr Version minimum_sdk{10, 0, 22621, 0};
    constexpr Version maximum_sdk{10, 9, 99999, 0};
    constexpr Version minimum_netfx{4, 6, 0};
    constexpr Version minimum_dotnet{10, 0, 0};
    constexpr Version maximum_dotnet{10, 0, 99999};
    const VersionConstraint dotnet10{minimum_dotnet, maximum_dotnet};
    const auto scope = tool_scope(capabilities);
    const bool builds = builds_source_editor || scope == ToolScope::Build || scope == ToolScope::Package;
    const bool packages = scope == ToolScope::Package;
    const auto has = [&](Capability capability) {
        return std::ranges::find(capabilities, capability) != capabilities.end();
    };
    Recipe result{{std::string(environment::engine_default_recipe)}, {}, {}, {}, {}};
    if (builds)
    {
        result.requirements.insert(result.requirements.end(),
                                   {{{RequirementKind::tool, msvc}, {minimum_compiler, maximum_compiler}},
                                    {{RequirementKind::sdk, windows_sdk}, {minimum_sdk, maximum_sdk}},
                                    {{RequirementKind::tool, unreal_dotnet}, dotnet10},
                                    {{RequirementKind::runtime, unreal_dotnet_runtime}, dotnet10},
                                    {{RequirementKind::tool, unreal_win64_platform}, {}},
                                    {{RequirementKind::tool, unreal_source_dependencies}, {}},
                                    {{RequirementKind::tool, unreal_build_tool}, {}}});
    }

    if (packages || builds_source_editor || has(Capability::EditorBuild))
    {
        result.requirements.push_back({{RequirementKind::sdk, netfx_sdk}, {minimum_netfx}});
    }

    if (packages || has(Capability::EditorBuild))
    {
        result.requirements.push_back({{RequirementKind::tool, unreal_automation_tool}, {}});
    }

    if (packages || has(Capability::AssetValidation) || has(Capability::AutomationTests))
    {
        result.requirements.insert(result.requirements.end(),
                                   {{{RequirementKind::tool, unreal_editor}, {}},
                                    {{RequirementKind::tool, unreal_shader_compile_worker}, {}},
                                    {{RequirementKind::runtime, unreal_vc_runtime}, {}}});
    }

    if (packages)
    {
        result.requirements.insert(result.requirements.end(),
                                   {{{RequirementKind::runtime, unreal_dotnet_desktop}, dotnet10},
                                    {{RequirementKind::tool, unreal_automation_scripts}, {}},
                                    {{RequirementKind::tool, unreal_pak}, {}},
                                    {{RequirementKind::tool, unreal_bootstrap_packaged_game}, {}}});
    }

    return result;
}

std::string source_recipe_guidance()
{
    return " Select the UE 5.9.0 CL 0 checkout at Git revision " +
           std::string(ue590_source.source_revision.hex) +
           " with readable Build.version and verified Git HEAD or Perforce import evidence, or select a "
           "standalone "
           "custom environment for an externally prepared checkout.";
}
} // namespace

source_control::GitRevisionView unreal_detail::pinned_revision()
{
    return ue590_source.source_revision;
}

std::optional<source_control::EngineImport> unreal_detail::inspect_p4_engine(
    const std::filesystem::path &root)
{
    return source_control::inspect_perforce_engine(root, pinned_revision());
}

source_control::EditorSource unreal_detail::inspect_ugs_source(const std::filesystem::path &project,
                                                               const std::filesystem::path &root)
{
    return source_control::inspect_ugs_source(project, root, pinned_revision());
}

std::string unreal_detail::source_package_label()
{
    const auto &version = ue590_source.version;
    return "Epic source Unreal " + std::to_string(version.major) + "." + std::to_string(version.minor) + "." +
           std::to_string(version.patch) + " CL " + std::to_string(ue590_source.changelist) + " / Git " +
           std::string(ue590_source.source_revision.hex);
}

UnrealBuildIdentity qualified_unreal_identity(QualifiedUnrealBuild build)
{
    if (build == QualifiedUnrealBuild::ue59_source)
    {
        return ue590_source;
    }

    const auto found = std::ranges::find(qualified_builds, build, &QualifiedBuild::build);
    if (found == std::end(qualified_builds))
    {
        throw std::logic_error("Unknown qualified Unreal build");
    }

    return found->identity;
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
                                                    const environment::VersionConstraint &, UnrealDotnetScope)
{
    return {environment::ObservationState::undetectable, {}, "Use a Windows x64 host"};
}

environment::Observation observe_unreal_source_requirement(const UnrealEngineLifecycle &,
                                                           const environment::RequirementId &,
                                                           const environment::VersionConstraint &,
                                                           UnrealSourceProbeScope)
{
    return {environment::ObservationState::undetectable, {}, "Use a Windows x64 host"};
}
#endif

UnrealEnvironmentResolution resolve_unreal_environment(const UnrealBuildIdentity &build,
                                                       UnrealEnvironmentPlatform host,
                                                       UnrealEnvironmentPlatform target,
                                                       std::span<const Capability> capabilities,
                                                       std::span<const environment::Recipe> custom,
                                                       std::string_view selected, bool builds_source_editor)
{
    if (host != win64 || target != win64)
    {
        throw std::invalid_argument("Unreal engine.default has no recipe for host " +
                                    std::string(platform_name(host)) + " and target " +
                                    std::string(platform_name(target)) +
                                    ". Select a Windows x64 host and Win64 target.");
    }

    std::vector<Recipe> catalog(custom.begin(), custom.end());
    const RecipeId root{std::string(selected)};
    if (build.distribution == source)
    {
        if (build != ue590_source)
        {
            throw std::invalid_argument("Unreal engine.default has no source recipe for " + describe(build) +
                                        "." + source_recipe_guidance());
        }

        catalog.push_back(source_recipe(capabilities, builds_source_editor));
        return {source_recipe_version, environment::resolve(catalog, std::span(&root, 1)),
                UnrealDotnetScope::Sdk, source};
    }

    const auto qualified = std::ranges::find(qualified_builds, build, &QualifiedBuild::identity);
    if (qualified == std::end(qualified_builds))
    {
        throw std::invalid_argument(
            "Unreal engine.default has no qualified recipe for " + describe(build) +
            ". Select an exact Epic Launcher build from docs/unreal-package-qualification.md.");
    }

    const auto scope = tool_scope(capabilities);
    catalog.push_back(default_recipe(*qualified, scope));
    const auto dotnet = scope == ToolScope::Build || scope == ToolScope::Package ? UnrealDotnetScope::Sdk
                                                                                 : UnrealDotnetScope::Host;
    return {launcher_recipe_version, environment::resolve(catalog, std::span(&root, 1)), dotnet, launcher};
}

bool matches_unreal_source_recipe(const UnrealEngineLifecycle &engine)
{
    return engine.distribution == UnrealBuildDistribution::SourceBuilt &&
           engine.source_version == ue590_source.version && engine.changelist == ue590_source.changelist &&
           engine.source_revision == ue590_source.source_revision.hex;
}

std::optional<environment::MachineComponent> unreal_source_machine_component(
    const environment::RequirementId &id)
{
    using environment::MachineComponent;
    using environment::RequirementId;
    if (id == RequirementId{RequirementKind::tool, msvc})
    {
        return MachineComponent::Msvc;
    }

    if (id == RequirementId{RequirementKind::sdk, windows_sdk})
    {
        return MachineComponent::WindowsSdk;
    }

    if (id == RequirementId{RequirementKind::sdk, netfx_sdk})
    {
        return MachineComponent::NetFxSdk;
    }

    if (id == RequirementId{RequirementKind::runtime, unreal_vc_runtime})
    {
        return MachineComponent::VcRuntime;
    }

    return {};
}

UnrealEnvironmentResolution resolve_unreal_environment(const std::filesystem::path &root,
                                                       const WorkflowEnvironment &workflow,
                                                       std::span<const environment::Recipe> custom,
                                                       const UnrealEngineLifecycle *lifecycle,
                                                       bool builds_checkout_editor)
{
    const auto host = current_unreal_environment_platform();
    if (host != win64)
    {
        throw std::runtime_error("Unreal engine.default requires a Windows x64 host and Win64 target");
    }

    // Portable planning currently guarantees a native target for every build and package step.
    const auto build_step =
        std::ranges::find_if(workflow.steps, [](const auto &step) { return step.build.has_value(); });
    const auto platform = build_step == workflow.steps.end()
                              ? build::resolve(build::BuildOperation::Build, {}, workflow.host).platform
                              : build_step->build->specification.platform;
    auto target = UnrealEnvironmentPlatform::Unknown;
    switch (platform)
    {
    case build::TargetPlatform::Windows:
        target = win64;
        break;
    case build::TargetPlatform::Linux:
        target = UnrealEnvironmentPlatform::Linux;
        break;
    case build::TargetPlatform::MacOS:
        target = UnrealEnvironmentPlatform::MacOS;
        break;
    }

    if (lifecycle && lifecycle->distribution == UnrealBuildDistribution::SourceBuilt)
    {
        if (!lifecycle->source_version || !lifecycle->changelist)
        {
            throw std::invalid_argument("Unreal source version could not be established." +
                                        source_recipe_guidance());
        }

        const UnrealBuildIdentity identity{source,
                                           *lifecycle->source_version,
                                           *lifecycle->changelist,
                                           "",
                                           {},
                                           {lifecycle->source_revision
                                                ? std::string_view(*lifecycle->source_revision)
                                                : std::string_view{}}};
        const bool builds_project_editor = std::ranges::any_of(workflow.steps, [](const auto &step) {
            return step.build && step.build->specification.role == build::BuildRole::Editor;
        });
        return resolve_unreal_environment(identity, host, target, workflow.capabilities, custom,
                                          workflow.recipe, builds_checkout_editor || builds_project_editor);
    }

    return resolve_unreal_environment(identify_unreal_environment(root), host, target, workflow.capabilities,
                                      custom, workflow.recipe);
}

UnrealEnvironmentResolution resolve_unreal_environment(const std::filesystem::path &root,
                                                       const WorkflowEnvironment &workflow,
                                                       std::span<const environment::Recipe> catalog,
                                                       const UnrealEngineLifecycle *lifecycle,
                                                       std::span<const EngineSetupAction> checkout_actions)
{
    auto scoped = workflow;
    std::vector<Capability> capabilities(workflow.capabilities.begin(), workflow.capabilities.end());
    const auto builds_checkout_target = std::ranges::any_of(checkout_actions, [](const auto &action) {
        return action.name == unreal_requirements::unreal_editor ||
               action.name == unreal_requirements::unreal_shader_compile_worker;
    });
    if (builds_checkout_target)
    {
        capabilities.push_back(Capability::Compilation);
        scoped.capabilities = capabilities;
    }

    const bool builds_checkout_editor = std::ranges::any_of(checkout_actions, [](const auto &action) {
        return action.name == unreal_requirements::unreal_editor;
    });
    return resolve_unreal_environment(root, scoped, catalog, lifecycle, builds_checkout_editor);
}

} // namespace dh
