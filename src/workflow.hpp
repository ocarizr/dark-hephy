#pragma once
#include "artifact_products.hpp"
#include "definition.hpp"
#include "environment.hpp"
#include "host_target.hpp"
#include "provisioning_types.hpp"
#include <darkhephy/engine_contracts/binding.hpp>
#include <darkhephy/source_evidence/source_proof.hpp>
#include <functional>
#include <span>

namespace dh
{
std::string_view capability_name(Capability capability);
std::string_view host_target_name(HostTarget target);

const EngineAdapter &resolve_adapter(std::span<const EngineAdapter> adapters, std::string_view provider,
                                     SourceLocation source = {});
// Converts custom declarations, preserving symbolic engine.default parents for adapter resolution.
std::vector<environment::Recipe> environment_recipes(const Definition &file);

std::optional<ResolvedContentPolicy> resolve_content_policy(
    const Definition &file, const std::optional<ContentPolicyReference> &reference);
void require_content_policy_execution_supported(const Definition &file, std::string_view workflow);

struct SecretBinding
{
    std::string name;
    std::string store;
    SecretProvider provider;
    bool operator==(const SecretBinding &) const = default;
};

struct ArchiveBinding
{
    std::string store;
    std::string destination;
    size_t producer_step;
    bool operator==(const ArchiveBinding &) const = default;
};

struct PublishEffect
{
    artifacts::PublicationRequest request;
    std::string path;
    size_t package_step; // One-based, as in the run evidence.
    std::optional<SecretBinding> credential{};
    bool operator==(const PublishEffect &) const = default;
};

struct ResolvedStep
{
    Operation operation;
    std::vector<Capability> required_capabilities;
    ResolvedPackageOptions package{};
    std::optional<PublishEffect> publish{};
    std::optional<ResolvedBuild> build{};
    std::optional<SecretBinding> secret{};
    std::optional<ResolvedEditorBundle> editor_bundle{};
    std::optional<ArchiveBinding> archive_publish{};
    std::optional<artifacts::UgsChannel> ugs_update{};

    engine::BoundOperation engine_operation() const
    {
        return {operation, build, package};
    }

    bool operator==(const ResolvedStep &) const = default;
};

inline bool requires_project_snapshot(const ResolvedStep &step)
{
    return static_cast<bool>(step.package.source_proof);
}

struct WorkflowEnvironment
{
    std::string_view recipe;
    std::vector<Capability> capabilities;
    bool setup;
    HostTarget host;
    std::span<const ResolvedStep> steps;
};

enum class EnvironmentPlanStatus
{
    Uninspected,
    Ready,
    Preparable,
    Blocked,
    Unknown,
};

struct EnvironmentInspection
{
    std::vector<DependencyInspection> requirements;
    std::string unresolved_recipe;
    std::vector<EngineSetupAction> engine_setup{};
    std::optional<unsigned> recipe_version{};
    std::string checkout_blocker{};
};

using InspectEnvironment = std::function<std::optional<EnvironmentInspection>(const WorkflowEnvironment &)>;
using FindPreparation = std::function<provisioning::Preview(const DependencyInspection &)>;
using FindMachineInstallation = std::function<provisioning::MachineInstallPreview(
    provisioning::MachineComponent, const environment::VersionConstraint &)>;
std::optional<std::string> build_context_value(BuildContextVariable key, std::string_view project,
                                               const build::Identity &identity,
                                               const PackageNamingEvidence &evidence);

using InspectPackageNaming =
    std::function<PackageNamingEvidence(const ResolvedBuild &, std::span<const ContextInterpolation>)>;

enum class PlanningScope
{
    Definition,
    Workflow,
};

struct StorePlanningFacts
{
    bool supported = true;
    bool uses_archive_producer = false;
    artifacts::ArchivePublication archive{};
    std::string_view archive_requirement{};
    const Located<std::string> *access_credential = nullptr;
    const Located<std::string> *request_credential = nullptr;
};

struct EditorBundleSelection
{
    size_t build_step;
    std::string name;
    std::string_view missing_editor_target;
    std::string_view missing_game_target;
};

build::BuildSpecification bind_build_request(const Step &step, HostTarget host);

struct PlanningPolicy
{
    using Steps = std::span<const Step>;
    StorePlanningFacts (*describe_store)(const StoreResource &) = nullptr;
    EditorBundleSelection (*select_editor_bundle)(const Definition &, Steps, size_t, HostTarget) = nullptr;
    void (*validate_independent_archive)(const Definition &, Steps, size_t, HostTarget) = nullptr;
    ArchiveBinding (*bind_archive)(const Definition &, Steps, size_t, HostTarget,
                                   const std::string &) = nullptr;
};

void validate_bindings(const Definition &file, HostTarget host = current_host_target(),
                       const PlanningPolicy &policy = {});

struct PlanningOptions
{
    InspectEnvironment inspect{};
    FindPreparation find_preparation{};
    QualifyBuildTarget qualify_build{};
    PlanningScope scope = PlanningScope::Definition;
    FindMachineInstallation find_machine_installation{};
    InspectPackageNaming inspect_package_naming{};
    std::function<EditorSourceStamp()> inspect_editor_source{};
    PlanningPolicy policy{};
};

struct EnvironmentPlan
{
    std::string recipe;
    EnvironmentPlanStatus status = EnvironmentPlanStatus::Uninspected;
    std::string reason;
    std::vector<PlannedDependency> requirements;
    std::vector<provisioning::Action> actions;
    std::vector<EngineSetupAction> engine_setup;
    std::optional<unsigned> recipe_version{};
    std::vector<provisioning::MachineInstallAction> machine_installs{};
};

std::string_view status_name(EnvironmentPlanStatus status);
std::string_view disposition_name(DependencyDisposition disposition);

class ResolvedPlan
{
  public:
    const std::string &workflow() const;
    const EngineResource &engine() const;
    HostTarget host() const;
    const std::vector<ResolvedStep> &steps() const;
    const EnvironmentPlan &environment() const;
    WorkflowEnvironment environment_selection() const;

  private:
    ResolvedPlan(std::string_view workflow, const EngineResource &engine, HostTarget host);
    friend ResolvedPlan plan(const Definition &, std::string_view, std::span<const EngineAdapter>, HostTarget,
                             const PlanningOptions &);

    std::string workflow_name;
    EngineResource engine_resource;
    HostTarget build_host;
    std::vector<ResolvedStep> resolved_steps;
    EnvironmentPlan environment_plan{};
};

ResolvedPlan plan(const Definition &file, std::string_view name, std::span<const EngineAdapter> adapters,
                  HostTarget host, const PlanningOptions &options = {});
using VerifyEnvironment = std::function<void(const EnvironmentPlan &)>;
int execute_plan(const ResolvedPlan &plan, const std::function<int(const ResolvedStep &, size_t)> &perform,
                 const VerifyEnvironment &verify = {});
} // namespace dh
