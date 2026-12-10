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

class ResolvedPlan
{
  public:
    const std::string &workflow() const;
    const EngineResource &engine() const;
    HostTarget target() const;
    const std::vector<ResolvedStep> &steps() const;

  private:
    ResolvedPlan(std::string_view workflow, const EngineResource &engine, HostTarget target);
    friend ResolvedPlan plan(const Definition &, std::string_view, std::span<const EngineAdapter>,
                             HostTarget);

    std::string workflow_name;
    EngineResource engine_resource;
    HostTarget host_target;
    std::vector<ResolvedStep> resolved_steps;
};

ResolvedPlan plan(const Definition &file, std::string_view name, std::span<const EngineAdapter> adapters,
                  HostTarget target);
int execute_plan(const ResolvedPlan &plan, const std::function<int(const ResolvedStep &, size_t)> &perform);
} // namespace dh
