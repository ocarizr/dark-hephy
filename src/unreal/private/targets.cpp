#include "discovery_internals.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cstdlib>
#include <fstream>
#include <platform_contracts/legacy/paths.hpp>
#include <ranges>
#include <result/throwing_boundary.hpp>
#include <sstream>
#include <stdexcept>
#include <unreal/targets.hpp>

namespace dh
{
namespace
{
namespace fs = std::filesystem;
namespace metadata = unreal_target_metadata;
using namespace build;
using enum UnrealTargetEligibility;
using namespace std::string_view_literals;

using namespace unreal_discovery;

constexpr auto installed_ini = "Engine/Config/BaseEngine.ini";
constexpr auto package_editor_configuration = BuildConfiguration::Development;

constexpr std::array build_operations{BuildOperation::Build, BuildOperation::Package};

struct EngineEvidence
{
    UnrealEngineLifecycle lifecycle;
    std::vector<metadata::InstalledVariant> installed_variants;
    std::string blocker;
};

void check_installed_overrides(const fs::path &root, const NativePlatform &platform)
{
    const auto relative = fs::path(platform.config_directory);
    const auto filename = relative.string() + "Engine.ini";
    const std::array overrides{
        root / "Engine/Config/DefaultEngine.ini",
        root / "Engine/Config" / relative / ("Base" + filename),
        root / "Engine/Config" / relative / filename,
        root / "Engine/Platforms" / relative / "Config" / ("Base" + filename),
        root / "Engine/Platforms" / relative / "Config" / filename,
    };
    for (const auto &path : overrides)
    {
        if (fs::is_regular_file(path) && metadata::has_installed_override(metadata::read(path)))
        {
            throw std::runtime_error("Resolve the installed platform override in " + path_utf8(path));
        }
    }
}

EngineEvidence inspect_engine(const fs::path &root, HostTarget host, const NativePlatform &platform,
                              const source_control::EngineImport *verified_import,
                              source_control::InspectEngine inspect_source)
{
    EngineEvidence evidence;
    evidence.lifecycle = inspect_engine_lifecycle(root, host, platform, verified_import, inspect_source);
    evidence.blocker = evidence.lifecycle.metadata_blocker;
    if (evidence.lifecycle.distribution == UnrealBuildDistribution::Installed)
    {
        try
        {
            check_installed_overrides(root, platform);
            evidence.installed_variants =
                metadata::installed_variants(metadata::read(root / installed_ini), platform.name);
        }
        catch (const std::runtime_error &error)
        {
            evidence.blocker = "Inspect Unreal engine metadata in " + path_utf8(root) + ": " + error.what();
        }
    }

    return evidence;
}

UnrealTargetCapability result(const BuildSpecification &spec, UnrealTargetEligibility status,
                              std::string reason, std::optional<UnrealDiscoveredTarget> target = {})
{
    return {spec, status, std::move(target), std::move(reason)};
}

std::string join(const std::vector<std::string> &items)
{
    std::string result;
    for (const auto &item : items)
    {
        if (!result.empty())
        {
            result += ", ";
        }

        result += item;
    }

    return result;
}

UnrealTargetCapability check_installed(const BuildSpecification &spec, const EngineEvidence &engine,
                                       const fs::path &root, const NativePlatform &platform,
                                       UnrealProjectKind project)
{
    const auto type =
        project == UnrealProjectKind::Native ? metadata::ProjectType::Code : metadata::ProjectType::Content;
    std::vector<std::string> missing;
    bool unknown_architecture = false;
    for (const auto &row : engine.installed_variants)
    {
        if (row.role != spec.role || row.configuration != spec.configuration ||
            (row.project != metadata::ProjectType::Any && row.project != type &&
             project != UnrealProjectKind::Unknown))
        {
            continue;
        }

        if (row.architecture.empty())
        {
            unknown_architecture = true;
        }

        if (row.architecture != platform.architecture)
        {
            continue;
        }

        if (row.required_file.empty() ||
            fs::is_regular_file(root / relative_evidence_path(row.required_file)))
        {
            return result(spec, Eligible, "InstalledPlatformConfigurations declares the variant");
        }

        missing.push_back(row.required_file);
    }

    if (unknown_architecture)
    {
        return result(spec, Unknown,
                      "InstalledPlatformConfigurations does not identify the required architecture");
    }

    if (!missing.empty())
    {
        return result(spec, Unsupported, "Restore the required installed platform payload: " + join(missing));
    }

    return result(spec, Unsupported,
                  "The installed engine matrix omits this role, configuration, architecture "
                  "or project type. Select an engine distribution that includes the variant");
}

bool has_launch_module(const ProjectEvidence &project, const metadata::TargetRules &rules)
{
    const auto filename = rules.launch_module.value_or("") + ".Build.cs";
    const auto folded = lower_ascii(filename);
    const auto matches = std::ranges::count_if(
        project.module_rules, [&](const auto &rule) { return lower_ascii(path_utf8(rule)) == folded; });
    return rules.launch_module && matches == 1 &&
           std::ranges::find(project.module_rules, fs::path(filename)) != project.module_rules.end();
}

std::optional<UnrealTargetCapability> native_variant_restriction(const BuildSpecification &spec,
                                                                 const NativeTarget &target,
                                                                 UnrealBuildDistribution distribution)
{
    const auto &rules = target.rules;
    if (distribution == UnrealBuildDistribution::Installed && rules.requires_unique_environment)
    {
        return result(spec, Unsupported,
                      target.name + " requires a unique build environment. Use a source-built engine");
    }

    if ((!rules.configurations.empty() && !rules.configurations.contains(spec.configuration)) ||
        (!rules.platforms.empty() && !rules.platforms.contains(spec.platform)))
    {
        return result(spec, Unsupported,
                      target.name + " excludes this configuration or platform in " +
                          path_utf8(target.evidence));
    }

    return std::nullopt;
}

UnrealTargetCapability select_native(const BuildSpecification &spec, const ProjectEvidence &project,
                                     UnrealBuildDistribution distribution)
{
    std::vector<std::string> declared;
    for (const auto &candidate : project.native_targets)
    {
        if (candidate.rules.role == spec.role && (!spec.target || candidate.name == *spec.target))
        {
            declared.push_back(candidate.name);
        }
    }

    if (declared.size() > 1)
    {
        return result(spec, Ambiguous,
                      "Multiple project targets declare this role: " + join(declared) +
                          ". Make the role unique or supply an explicit target binding");
    }

    if (!project.unresolved_rules.empty())
    {
        return result(spec, Unknown,
                      "Read-only inspection could not determine all target roles. Verify: " +
                          join(project.unresolved_rules));
    }

    if (declared.empty())
    {
        if (spec.target)
        {
            return result(spec, Unsupported,
                          "No project target named '" + *spec.target + "' declares the requested role");
        }

        return result(spec, Unsupported, "Declare a project TargetRules class with the requested TargetType");
    }

    const auto &name = declared.front();
    const auto duplicates = std::ranges::count_if(project.native_targets, [&](const auto &candidate) {
        return lower_ascii(candidate.name) == lower_ascii(name);
    });
    if (duplicates > 1)
    {
        return result(spec, Ambiguous, "The project target name has conflicting definitions: " + name);
    }

    const auto target = std::ranges::find_if(project.native_targets,
                                             [&](const auto &candidate) { return candidate.name == name; });
    if (const auto restriction = native_variant_restriction(spec, *target, distribution))
    {
        return *restriction;
    }

    if (spec.role == BuildRole::Program && !has_launch_module(project, target->rules))
    {
        return result(spec, Unknown, name + " requires one project build rule for its literal launch module");
    }

    return result(spec, Eligible, "Literal project TargetRules and engine metadata cover the variant",
                  UnrealDiscoveredTarget{target->name, spec.role, target->evidence});
}

UnrealTargetCapability select_project_target(const BuildSpecification &spec, const ProjectEvidence &project,
                                             const StockTargets &stock, std::string_view stock_name,
                                             UnrealBuildDistribution distribution)
{
    if (!project.blocker.empty())
    {
        return result(spec, Unknown, project.blocker);
    }

    if (project.kind == UnrealProjectKind::Native)
    {
        return select_native(spec, project, distribution);
    }

    if (!project.unresolved_rules.empty())
    {
        return result(spec, Unknown, "Inspect unresolved source: " + join(project.unresolved_rules));
    }

    if (spec.target && *spec.target != stock_name)
    {
        return result(spec, Unsupported,
                      "No stock target named '" + *spec.target + "' declares the requested role");
    }

    const auto target = stock.find({spec.role, spec.configuration});
    if (target == stock.end())
    {
        return result(spec, Unknown,
                      "Find an exact " + std::string(stock_name) +
                          " engine receipt and launch product for this variant");
    }

    return result(spec, Eligible, "Stock target receipt and launch product cover the variant",
                  target->second);
}

std::optional<UnrealTargetCapability> inspect_cook_editor(const BuildSpecification &spec,
                                                          const EngineEvidence &engine, const fs::path &root,
                                                          const NativePlatform &platform,
                                                          const ProjectEvidence &project,
                                                          const StockTargets &stock)
{
    const BuildSpecification editor{BuildOperation::Build, BuildRole::Editor, package_editor_configuration,
                                    spec.platform};
    if (engine.lifecycle.distribution == UnrealBuildDistribution::Installed)
    {
        const auto available = check_installed(editor, engine, root, platform, project.kind);
        if (available.eligibility != Eligible)
        {
            return result(spec, available.eligibility,
                          "Packaging requires a Development Editor for cooking. " + available.diagnostic);
        }
    }

    if (project.kind == UnrealProjectKind::Native &&
        std::ranges::none_of(project.native_targets,
                             [](const auto &candidate) { return candidate.rules.role == BuildRole::Editor; }))
    {
        return result(spec, Unknown,
                      "Verify a Development Editor for cooking or declare a project Editor target");
    }

    const auto editor_target =
        select_project_target(editor, project, stock, "UnrealEditor", engine.lifecycle.distribution);
    if (editor_target.eligibility != Eligible)
    {
        return result(spec, editor_target.eligibility,
                      "Packaging requires a Development Editor for cooking. " + editor_target.diagnostic);
    }

    if (!engine.lifecycle.package_blocker.empty())
    {
        return result(spec, Unknown, engine.lifecycle.package_blocker);
    }

    return std::nullopt;
}

std::optional<UnrealTargetCapability> program_restriction(const BuildSpecification &spec,
                                                          UnrealBuildDistribution distribution,
                                                          const ProjectEvidence &project)
{
    if (spec.role == BuildRole::Program)
    {
        if (distribution != UnrealBuildDistribution::SourceBuilt)
        {
            return result(spec, Unsupported, "Project Program compilation requires a source-built engine");
        }

        if (project.kind == UnrealProjectKind::ContentOnly && project.blocker.empty() &&
            project.unresolved_rules.empty())
        {
            return result(spec, Unsupported, "Declare a project TargetRules class with TargetType.Program");
        }
    }

    return std::nullopt;
}

UnrealTargetCapability inspect_variant(const BuildSpecification &spec, HostTarget host,
                                       const EngineEvidence &engine, const fs::path &root,
                                       const NativePlatform &platform, const ProjectEvidence &project,
                                       const StockTargets &stock, std::string_view stock_name)
{
    try
    {
        dh::legacy::value_or_throw(
            resolve(spec.operation, {spec.role, spec.configuration, spec.platform, spec.target}, host));
    }
    catch (const std::invalid_argument &error)
    {
        return result(spec, Unsupported, error.what());
    }

    try
    {
        if (!engine.blocker.empty())
        {
            return result(spec, Unknown, engine.blocker);
        }

        if (const auto restriction = program_restriction(spec, engine.lifecycle.distribution, project))
        {
            return *restriction;
        }

        if (engine.lifecycle.distribution == UnrealBuildDistribution::Installed)
        {
            const auto available = check_installed(spec, engine, root, platform, project.kind);
            if (available.eligibility != Eligible)
            {
                return available;
            }
        }

        auto target = select_project_target(spec, project, stock, stock_name, engine.lifecycle.distribution);
        if (target.eligibility != Eligible)
        {
            return target;
        }

        if ((spec.operation == BuildOperation::Build || project.kind == UnrealProjectKind::Native ||
             engine.lifecycle.distribution == UnrealBuildDistribution::SourceBuilt) &&
            !engine.lifecycle.compile_blocker.empty())
        {
            return result(spec, Unknown, engine.lifecycle.compile_blocker);
        }

        if (spec.operation == BuildOperation::Package)
        {
            if (const auto blocker = inspect_cook_editor(spec, engine, root, platform, project, stock))
            {
                return *blocker;
            }
        }

        return target;
    }
    catch (const std::runtime_error &error)
    {
        return result(spec, Unknown, error.what());
    }
}

std::string describe(const BuildSpecification &spec)
{
    const auto operation = spec.operation == BuildOperation::Package ? "package " : "build ";
    return operation + std::string(dh::legacy::value_or_throw(role_name(spec.role))) +
           (spec.target ? " '" + *spec.target + "'" : "") + " " +
           std::string(dh::legacy::value_or_throw(configuration_name(spec.configuration))) + " for " +
           std::string(dh::legacy::value_or_throw(platform_name(spec.platform)));
}
} // namespace

UnrealTargetDiscovery discover_unreal_targets(const fs::path &engine_root, const fs::path &project,
                                              HostTarget host, bool source_setup,
                                              const source_control::EngineImport *verified_import,
                                              source_control::InspectEngine inspect_source)
{
    const auto platform = native_platform(host);
    const auto target_platform =
        dh::legacy::value_or_throw(resolve(BuildOperation::Build, {}, host)).platform;
    auto engine = inspect_engine(engine_root, host, platform, verified_import, inspect_source);
    const auto project_evidence = inspect_project(project);
    UnrealTargetDiscovery discovery{
        host, engine.lifecycle.distribution, project_evidence.kind, {}, {}, engine.lifecycle};
    if (source_setup && engine.lifecycle.distribution == UnrealBuildDistribution::SourceBuilt &&
        project_evidence.kind == UnrealProjectKind::Native)
    {
        engine.lifecycle.compile_blocker.clear();
        engine.lifecycle.package_blocker.clear();
    }

    for (const auto &target : project_evidence.native_targets)
    {
        if (target.rules.role)
        {
            discovery.targets.push_back({target.name, *target.rules.role, target.evidence});
        }
    }

    const auto stock =
        project_evidence.kind == UnrealProjectKind::ContentOnly && engine.lifecycle.changelist.has_value()
            ? inspect_stock(engine_root, platform, std::to_string(*engine.lifecycle.changelist))
            : StockTargets{};
    for (const auto &entry : stock)
    {
        const auto &target = entry.second;
        if (std::ranges::none_of(discovery.targets,
                                 [&target](const auto &known) { return known.name == target.name; }))
        {
            discovery.targets.push_back(target);
        }
    }

    const auto add_variants = [&](BuildRole role, std::string_view stock_name) {
        for (const auto operation : build_operations)
        {
            for (const auto configuration : configurations)
            {
                BuildSpecification spec{operation, role, configuration, target_platform};
                const auto qualify = [&] {
                    return inspect_variant(spec, host, engine, engine_root, platform, project_evidence, stock,
                                           stock_name);
                };
                discovery.capabilities.push_back(qualify());
                for (const auto &target : discovery.targets)
                {
                    if (target.role == role)
                    {
                        spec.target = target.name;
                        discovery.capabilities.push_back(qualify());
                    }
                }
            }
        }
    };
    for (const auto &[role, stock_name] : stock_targets)
    {
        add_variants(role, stock_name);
    }

    add_variants(BuildRole::Program, {});

    return discovery;
}

UnrealTargetCapability UnrealTargetDiscovery::qualify(const BuildSpecification &request) const
{
    auto capability = result(request, Unknown, "The requested variant has no discovery evidence");
    std::string requested = "Unreal build specification";
    try
    {
        requested = describe(request);
        dh::legacy::value_or_throw(
            resolve(request.operation,
                    {request.role, request.configuration, request.platform, request.target}, host));
        const auto found = std::ranges::find(capabilities, request, &UnrealTargetCapability::specification);
        if (found != capabilities.end())
        {
            capability = *found;
        }
        else if (request.target)
        {
            auto automatic = request;
            automatic.target.reset();
            const auto fallback =
                std::ranges::find(capabilities, automatic, &UnrealTargetCapability::specification);
            if (fallback != capabilities.end() && fallback->eligibility == Unknown)
            {
                capability.diagnostic = fallback->diagnostic;
            }
            else
            {
                capability = result(request, Unsupported,
                                    "No target named '" + *request.target + "' declares the requested role");
            }
        }
    }
    catch (const std::invalid_argument &error)
    {
        capability = result(request, Unsupported, error.what());
    }

    if (capability.eligibility != Eligible)
    {
        std::vector<std::string> alternatives;
        for (const auto &candidate : capabilities)
        {
            if (candidate.specification.operation == request.operation && candidate.eligibility == Eligible &&
                candidate.target)
            {
                auto automatic = candidate.specification;
                automatic.target.reset();
                auto alternative = describe(automatic) + " (" + candidate.target->name + ")";
                if (std::ranges::find(alternatives, alternative) == alternatives.end())
                {
                    alternatives.push_back(std::move(alternative));
                }
            }
        }

        const auto available = alternatives.empty() ? "No eligible alternatives confirmed."
                                                    : "Eligible alternatives: " + join(alternatives) + ".";
        capability.diagnostic = requested + ": " + capability.diagnostic +
                                (capability.diagnostic.ends_with('.') ? " " : ". ") + available;
    }

    return capability;
}
} // namespace dh
