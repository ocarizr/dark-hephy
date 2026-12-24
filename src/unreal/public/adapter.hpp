#pragma once
#include <artifacts/publication_compatibility.hpp>
#include <engine_contracts/adapter.hpp>
#include <filesystem>
#include <functional>
#include <map>
#include <platform_contracts/process.hpp>
#include <source_evidence/snapshot.hpp>
#include <string>
#include <unreal/package_evidence.hpp>
#include <unreal/targets.hpp>
#include <vector>

namespace dh
{
inline constexpr auto unreal_provider = "unreal";
inline constexpr Capability unreal_capabilities[]{Capability::EditorBuild, Capability::AssetValidation,
                                                  Capability::AutomationTests, Capability::Compilation,
                                                  Capability::Packaging};
inline constexpr PackageNamingRules unreal_package_naming{
    "Unreal", [](const ResolvedBuild &build) {
        if (!build.target)
        {
            return Result<bool>::success(false);
        }

        auto label = build::role_label(build.specification.role);
        if (auto *error = label.error_if())
        {
            return Result<bool>::failure(std::move(*error));
        }

        return Result<bool>::success(*build.target == "Unreal" + *label.value_if());
    }};
inline constexpr EngineAdapter unreal_adapter{unreal_provider, unreal_capabilities, unreal_package_naming};

inline PackageNamingEvidence package_source_naming(const UnrealProjectSource &source, bool needs_revision)
{
    PackageNamingEvidence evidence;
    if (needs_revision || source.perforce)
    {
        evidence.source_revision = source.revision();
    }

    if (source.perforce)
    {
        const auto &snapshot = *source.perforce;
        evidence.source_diagnostic = snapshot.diagnostic;
        evidence.project_snapshot = snapshot;
        if (snapshot.state == source_control::State::Verified)
        {
            evidence.source_changelist = snapshot.change;
        }
    }

    return evidence;
}

inline Result<void> verify_package_source(const std::filesystem::path &project,
                                          const ResolvedPackageOptions &package,
                                          source_control::InspectProject inspect)
{
    if (package.source_revision || package.project_snapshot)
    {
        if (!inspect)
        {
            return Result<void>::failure(
                {ErrorCode::Unavailable, "Project source inspection is unavailable"});
        }

        auto inspected = inspect({project});
        if (auto *error = inspected.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto &current = *inspected.value_if();
        if (current.revision() != package.source_revision || current.perforce != package.project_snapshot)
        {
            return Result<void>::failure(
                {ErrorCode::DependencyFailure, "Project source changed after planning the package"});
        }

        if (current.perforce && package.strict.value_or(false) &&
            current.perforce->state != source_control::State::Verified)
        {
            return Result<void>::failure({ErrorCode::DependencyFailure, current.perforce->diagnostic});
        }
    }

    return Result<void>::success();
}

using UnrealProcessContext = platform::ProcessContext;

struct UnrealTools
{
    std::filesystem::path editor, dotnet, automation, root;
    std::optional<source_control::GitWorkspace> git_workspace{};
    source_control::InspectProject project_source{};
    source_control::InspectEngine engine_source{};
};

QualifyBuildTarget unreal_build_target_resolver(
    std::filesystem::path root, std::filesystem::path project, HostTarget host, bool source_setup = false,
    std::optional<UnrealEngineLifecycle> *inspected_engine = nullptr,
    std::optional<source_control::EngineImport> verified_import = {},
    source_control::InspectEngine inspect_source = nullptr);

struct UnrealSourcePreparation
{
    std::vector<EngineSetupAction> actions;
    std::string blocker;
};

bool supports_unreal_source_setup(HostTarget host);
UnrealSourcePreparation inspect_unreal_source_setup(const UnrealEngineLifecycle &engine, HostTarget host,
                                                    std::span<const Operation> selected_operations);
Result<UnrealEngineLifecycle> reinspect_unreal_source(const UnrealEngineLifecycle &engine, HostTarget host);
using VerifySourcePrerequisites = std::function<Result<void>(const UnrealEngineLifecycle &)>;
Result<void> prepare_unreal_source(const UnrealEngineLifecycle &engine, HostTarget host,
                                   std::span<const Operation> selected_operations,
                                   std::span<const EngineSetupAction> planned,
                                   const std::filesystem::path &output, const UnrealProcessContext &process,
                                   const VerifySourcePrerequisites &verify_prerequisites);

class UnrealOperationPorts final : public engine::DescribePort,
                                   public engine::ProbePort,
                                   public engine::LowerPort,
                                   public engine::CollectPort
{
  public:
    explicit UnrealOperationPorts(UnrealTools tools = {});

    EngineAdapter describe() const override;
    engine::ProbeResult probe(const engine::ProbeRequest &request) const override;
    Result<engine::LoweredOperation> lower(const engine::LowerRequest &request) const override;
    engine::Collection collect(engine::EvidenceKind expected,
                               const engine::CompletedOperation &completed) const override;

    Result<engine::CompletedOperation> run(const engine::LowerRequest &request, const engine::Work &work,
                                           std::optional<artifacts::VerifiedProduct> *verified,
                                           const UnrealProcessContext &process) const;

  private:
    UnrealTools tools;
};

EngineAdapter unreal_package_adapter(const std::filesystem::path &root, HostTarget target,
                                     source_control::InspectEngine inspect_source = nullptr);
Result<void> validate_unreal_package_output(const std::filesystem::path &project,
                                            const std::filesystem::path &output);
Result<UnrealTools> locate(const std::filesystem::path &root, HostTarget target);
Result<UnrealTools> locate_program_tools(const std::filesystem::path &root, HostTarget target);
Result<std::vector<std::string>> package_arguments(const std::string &project, const std::string &archive,
                                                   HostTarget target);
} // namespace dh
