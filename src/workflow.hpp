#pragma once
#include "model.hpp"
#include <functional>
#include <span>

namespace dh
{
enum class Capability
{
    EditorBuild,
    AssetValidation,
    AutomationTests,
    DevelopmentPackage,
    PackageSceneSelection,
    PackageBootScene,
    StrictPackage,
};

enum class HostTarget
{
    Windows,
    Linux,
    MacOS,
};

constexpr HostTarget current_host_target()
{
#if defined(_WIN32)
    return HostTarget::Windows;
#elif defined(__APPLE__)
    return HostTarget::MacOS;
#else
    return HostTarget::Linux;
#endif
}

std::string_view operation_name(Operation operation);
std::string_view capability_name(Capability capability);
std::string_view host_target_name(HostTarget target);

struct EngineAdapter
{
    std::string_view provider;
    std::span<const Capability> capabilities;
};

const EngineAdapter &resolve_adapter(std::span<const EngineAdapter> adapters, std::string_view provider);
// Converts custom declarations, preserving symbolic engine.default parents for adapter resolution.
std::vector<environment::Recipe> environment_recipes(const Definition &file);

struct WorkflowEnvironment
{
    std::string_view recipe;
    std::vector<Capability> capabilities;
    bool setup = false;
};

WorkflowEnvironment workflow_environment(const Definition &file, std::string_view workflow);
void validate_bindings(const Definition &file);
void require_supported_environment(const Definition &file, std::string_view name);

struct ResolvedScene
{
    std::string name;
    std::string asset_id;
    SourceLocation source;
    bool operator==(const ResolvedScene &) const = default;
};

struct ResolvedPackageOptions
{
    std::vector<ResolvedScene> scenes;
    std::optional<ResolvedScene> boot;
    std::optional<bool> strict;
    bool operator==(const ResolvedPackageOptions &) const = default;
};

struct PublishEffect
{
    std::string store;
    std::string path;
    size_t package_step; // One-based, as in the run evidence.
    bool operator==(const PublishEffect &) const = default;
};

struct ResolvedStep
{
    Operation operation;
    std::vector<Capability> required_capabilities;
    ResolvedPackageOptions package{};
    std::optional<PublishEffect> publish{};
    bool operator==(const ResolvedStep &) const = default;
};

enum class EnvironmentPlanStatus
{
    Uninspected,
    Ready,
    Preparable,
    Blocked,
    Unknown,
};

enum class DependencyDisposition
{
    Reused,
    Preparable,
    Blocked,
    Denied,
    Unknown,
};

struct DependencyInspection
{
    environment::RequirementId id;
    environment::Inspection inspection;
    bool from_engine;
};

struct EnvironmentInspection
{
    std::vector<DependencyInspection> requirements;
    std::string unresolved_recipe;
};

inline constexpr std::string_view activate_staged_dependency = "activate_staged_dependency";

struct StagedActivation
{
    environment::RequirementId id;
    environment::Version version;
    std::string source;
    std::string destination;
};

enum class PreparationFailure
{
    Unavailable,
    Denied,
};

struct PreparationUnavailable
{
    PreparationFailure failure;
    std::string reason;
};

using Preparation = std::variant<StagedActivation, PreparationUnavailable>;
using InspectEnvironment = std::function<std::optional<EnvironmentInspection>(const WorkflowEnvironment &)>;
using FindPreparation = std::function<Preparation(const DependencyInspection &)>;

struct PlannedDependency
{
    DependencyInspection dependency;
    DependencyDisposition disposition;
    std::string reason;
};

struct EnvironmentPlan
{
    std::string recipe;
    EnvironmentPlanStatus status = EnvironmentPlanStatus::Uninspected;
    std::string reason;
    std::vector<PlannedDependency> requirements;
    std::vector<StagedActivation> actions;
};

std::string_view status_name(EnvironmentPlanStatus status);
std::string_view disposition_name(DependencyDisposition disposition);

class ResolvedPlan
{
  public:
    const std::string &workflow() const;
    const EngineResource &engine() const;
    HostTarget target() const;
    const std::vector<ResolvedStep> &steps() const;
    const EnvironmentPlan &environment() const;

  private:
    ResolvedPlan(std::string_view workflow, const EngineResource &engine, HostTarget target);
    friend ResolvedPlan plan(const Definition &, std::string_view, std::span<const EngineAdapter>, HostTarget,
                             const InspectEnvironment &, const FindPreparation &);

    std::string workflow_name;
    EngineResource engine_resource;
    HostTarget host_target;
    std::vector<ResolvedStep> resolved_steps;
    EnvironmentPlan environment_plan{};
};

ResolvedPlan plan(const Definition &file, std::string_view name, std::span<const EngineAdapter> adapters,
                  HostTarget target, const InspectEnvironment &inspect = {},
                  const FindPreparation &find_preparation = {});
int execute_plan(const ResolvedPlan &plan, const std::function<int(const ResolvedStep &, size_t)> &perform);
} // namespace dh
