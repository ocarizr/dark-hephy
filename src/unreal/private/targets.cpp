#include "adapter_internals.hpp"
#include "discovery_internals.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cstdlib>
#include <ranges>
#include <sstream>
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

constexpr auto package_editor_configuration = BuildConfiguration::Development;

constexpr std::array build_operations{BuildOperation::Build, BuildOperation::Package};

struct EngineEvidence
{
    UnrealEngineLifecycle lifecycle;
    std::vector<metadata::InstalledVariant> installed_variants;
    std::string blocker;
};

EngineEvidence inspect_engine(const fs::path &root, HostTarget host, const NativePlatform &platform,
                              const source_control::EngineImport *verified_import,
                              source_control::InspectEngine inspect_source)
{
    EngineEvidence evidence;
    evidence.lifecycle = inspect_engine_lifecycle(root, host, platform, verified_import, inspect_source);
    evidence.blocker = evidence.lifecycle.metadata_blocker;
    if (evidence.lifecycle.distribution == UnrealBuildDistribution::Installed)
    {
        auto observed = observe_installed_variants(root, platform);
        if (auto *error = observed.error_if())
        {
            evidence.blocker =
                "Inspect Unreal engine metadata in " + diagnostic_path(root) + ": " + error->message;
        }
        else
        {
            evidence.installed_variants = std::move(*observed.value_if());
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

Result<bool> has_installed_payload(const fs::path &root, const metadata::InstalledVariant &row)
{
    if (row.required_file.empty())
    {
        return Result<bool>::success(true);
    }

    auto relative = relative_evidence_path(row.required_file);
    if (auto *error = relative.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    return unreal_detail::unreal_regular_file(root / *relative.value_if());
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

        auto payload = has_installed_payload(root, row);
        if (auto *error = payload.error_if())
        {
            return result(spec, Unknown, std::move(error->message));
        }

        if (*payload.value_if())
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
    const auto matches = std::ranges::count_if(project.module_rules,
                                               [&](const auto &rule) { return lower_ascii(rule) == folded; });
    return rules.launch_module && matches == 1 &&
           std::ranges::find(project.module_rules, filename) != project.module_rules.end();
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
                          diagnostic_path(target.evidence));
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
    auto validated =
        resolve(spec.operation, {spec.role, spec.configuration, spec.platform, spec.target}, host);
    if (auto *error = validated.error_if())
    {
        return result(spec, Unsupported, std::move(error->message));
    }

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

Result<std::string> describe(const BuildSpecification &spec)
{
    auto role = role_name(spec.role);
    auto configuration = configuration_name(spec.configuration);
    auto platform = platform_name(spec.platform);
    for (auto *label : {&role, &configuration, &platform})
    {
        if (auto *error = label->error_if())
        {
            return Result<std::string>::failure(std::move(*error));
        }
    }

    const auto operation = spec.operation == BuildOperation::Package ? "package " : "build ";
    return Result<std::string>::success(
        operation + std::string(*role.value_if()) + (spec.target ? " '" + *spec.target + "'" : "") + " " +
        std::string(*configuration.value_if()) + " for " + std::string(*platform.value_if()));
}

std::string eligible_alternatives(std::span<const UnrealTargetCapability> capabilities,
                                  BuildOperation operation)
{
    std::vector<std::string> alternatives;
    for (const auto &candidate : capabilities)
    {
        if (candidate.specification.operation == operation && candidate.eligibility == Eligible &&
            candidate.target)
        {
            auto automatic = candidate.specification;
            automatic.target.reset();
            auto label = describe(automatic);
            if (!label)
            {
                continue;
            }

            auto alternative = *label.value_if() + " (" + candidate.target->name + ")";
            if (std::ranges::find(alternatives, alternative) == alternatives.end())
            {
                alternatives.push_back(std::move(alternative));
            }
        }
    }

    return alternatives.empty() ? "No eligible alternatives confirmed."
                                : "Eligible alternatives: " + join(alternatives) + ".";
}
} // namespace

UnrealTargetDiscovery discover_unreal_targets(const fs::path &engine_root, const fs::path &project,
                                              HostTarget host, bool source_setup,
                                              const source_control::EngineImport *verified_import,
                                              source_control::InspectEngine inspect_source)
{
    auto native = resolve(BuildOperation::Build, {}, host);
    if (auto *error = native.error_if())
    {
        UnrealEngineLifecycle lifecycle;
        lifecycle.root = engine_root;
        lifecycle.metadata_blocker = std::move(error->message);
        return {
            host, UnrealBuildDistribution::Unknown, UnrealProjectKind::Unknown, {}, {}, std::move(lifecycle)};
    }

    const auto target_platform = native.value_if()->platform;
    auto native_layout = native_platform(host);
    if (auto *error = native_layout.error_if())
    {
        UnrealEngineLifecycle lifecycle;
        lifecycle.root = engine_root;
        lifecycle.metadata_blocker = std::move(error->message);
        return {
            host, UnrealBuildDistribution::Unknown, UnrealProjectKind::Unknown, {}, {}, std::move(lifecycle)};
    }

    const auto &platform = *native_layout.value_if();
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
    auto description = describe(request);
    auto specification = resolve(
        request.operation, {request.role, request.configuration, request.platform, request.target}, host);
    const auto requested =
        description ? std::move(*description.value_if()) : std::string("Unreal build specification");
    if (auto *error = description.error_if())
    {
        capability = result(request, Unsupported, std::move(error->message));
    }
    else if (auto *invalid = specification.error_if())
    {
        capability = result(request, Unsupported, std::move(invalid->message));
    }
    else
    {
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

    if (capability.eligibility != Eligible)
    {
        const auto available = eligible_alternatives(capabilities, request.operation);
        capability.diagnostic = requested + ": " + capability.diagnostic +
                                (capability.diagnostic.ends_with('.') ? " " : ". ") + available;
    }

    return capability;
}
} // namespace dh
