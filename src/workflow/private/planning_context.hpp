#pragma once
#include <workflow/planning.hpp>

namespace dh::workflow_detail
{

struct SymbolKind
{
    std::string_view name;
    std::string_view plural;
    std::string_view reference_type;
};

constexpr SymbolKind scene_kind{"scene", "scenes", "a scene reference"};
constexpr SymbolKind store_kind{"store", "stores", "a store reference"};
constexpr SymbolKind environment_kind{"environment", "environments", "an environment reference"};
constexpr SymbolKind content_policy_kind{content::policy_keyword, "content policies",
                                         content::policy_reference_type};
constexpr std::string_view pipeline_kind = "pipeline";

Error fail_reference(const Definition &file, const SymbolKind &expected, std::string_view name,
                     SourceLocation source, const auto &candidates)
{
    const bool engine_default = name == environment::engine_default_recipe;
    const std::pair<std::string_view, bool> matches[]{
        {scene_kind.name, file.engine.scenes.contains(name)},
        {store_kind.name, file.stores.contains(name)},
        {environment_kind.name, engine_default || file.environments.contains(name)},
        {pipeline_kind, file.pipelines.contains(name)},
        {content_policy_kind.name, file.content_policies.contains(name)},
    };
    std::string kinds;
    for (const auto &[kind, found] : matches)
    {
        if (found)
        {
            if (!kinds.empty())
            {
                kinds += ", ";
            }

            kinds += kind;
        }
    }

    auto message = kinds.empty()
                       ? "unknown " + std::string(expected.name) + " '" + std::string(name) + "'"
                       : "expected " + std::string(expected.reference_type) + ", but '" + std::string(name) +
                             (engine_default ? "' is a built-in " : "' is declared as ") + kinds;
    const bool include_default = expected.name == environment_kind.name;
    if (include_default || !candidates.empty())
    {
        message += "; available ";
        message += expected.plural;
        message += ':';
        std::string_view separator = " @";
        if (include_default)
        {
            message += separator;
            message += environment::engine_default_recipe;
            separator = ", @";
        }

        for (const auto &candidate : candidates)
        {
            message += separator;
            message += candidate.first;
            separator = ", @";
        }
    }

    return {ErrorCode::InvalidInput, at_source(source, message)};
}

// These dependencies still use exceptions. Translate at the call until CPP-11/12
// move the originating API to an explicit result.
Result<void> check_logical_name(std::string_view name);
Result<EditorBundleSelection> read_selection(const PlanningPolicy &policy, const Definition &file,
                                             PlanningPolicy::Steps steps, size_t index, HostTarget host);
Result<ArchiveBinding> bind_selected_archive(const PlanningPolicy &policy, const Definition &file,
                                             PlanningPolicy::Steps steps, size_t index, HostTarget host,
                                             const std::string &store);
Result<void> validate_selected_archive(const PlanningPolicy &policy, const Definition &file,
                                       PlanningPolicy::Steps steps, size_t index, HostTarget host);

struct CapabilityRequirement
{
    Capability capability;
    SourceLocation source{};
};

Result<std::vector<Step>> workflow_steps(const Definition &file, std::string_view name);
Result<std::string_view> bind_pipeline_environment(const Definition &file, const Pipeline &pipeline);
std::vector<environment::Recipe> offline_environment_recipes(const Definition &file);
Result<void> validate_environment_recipe(const Definition &file, std::span<const environment::Recipe> catalog,
                                         const environment::RecipeId &selected);
Result<void> require_step_capabilities(const Step &step, const EngineAdapter &adapter,
                                       ResolvedStep &resolved);

struct PlanStepContext
{
    const Definition &file;
    const std::vector<Step> &steps;
    std::vector<ResolvedStep> &prior;
    size_t index;
    size_t package_step;
    HostTarget host;
    const EngineAdapter &adapter;
    const PlanningPolicy &policy;
};

Result<ResolvedStep> resolve_step(const PlanStepContext &context);
Result<void> resolve_publication(const PlanStepContext &context, ResolvedStep &resolved);
Result<EditorBundleSelection> select_editor_bundle(const PlanStepContext &context);
Result<void> attach_build_target(ResolvedBuild &build, std::string target);
Result<void> attach_bundle_target(const Step &step, const EditorBundleSelection &selection,
                                  ResolvedStep &resolved, std::string target);
Result<ResolvedPackageOptions> bind_package(const Definition &file, const PackageOptions &options);
Result<void> resolve_package_name(const Step &step, const EngineResource &engine, const ResolvedBuild &build,
                                  const PackageNamingRules &rules, PackageNamingEvidence evidence,
                                  ResolvedPackageOptions &package);
bool has_explicit_build_request(const Step &step);
using StoreIterator = decltype(Definition::stores)::const_iterator;
Result<StoreIterator> bind_publish_store(const Definition &file, const Step &step);
Result<void> require_game_package_producer(const Step &publication, const Step *package);
Result<std::optional<artifacts::ArchivePublication>> bind_archive_publication(
    const Step &step, const Step *package, const StorePlanningFacts &facts);
Result<SecretBinding> bind_secret(const Definition &file, const Located<std::string> &reference);
Result<SecretBinding> bind_secret(const Definition &file, const Step &step);
StorePlanningFacts store_facts(const Definition &file, StoreIterator store, const PlanningPolicy &policy);
Result<void> validate_workflow_steps(const Definition &file, const std::vector<Step> &steps, HostTarget host,
                                     const PlanningPolicy &policy);
Result<void> plan_dependencies(EnvironmentPlan &result, const WorkflowEnvironment &selected,
                               EnvironmentInspection evidence, const PlanningOptions &options);
} // namespace dh::workflow_detail
