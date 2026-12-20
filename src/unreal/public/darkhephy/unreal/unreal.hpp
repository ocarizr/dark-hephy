#pragma once
#include "darkhephy/artifacts/artifacts.hpp"
#include "darkhephy/unreal/unreal_package.hpp"
#include "darkhephy/unreal/unreal_targets.hpp"
#include <darkhephy/engine_contracts/engine.hpp>
#include <darkhephy/platform_contracts/process.hpp>
#include <darkhephy/source_evidence/source_snapshot.hpp>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace dh
{
inline constexpr auto unreal_provider = "unreal";
inline constexpr auto unreal_project_extension = ".uproject";
inline constexpr Capability unreal_capabilities[]{Capability::EditorBuild, Capability::AssetValidation,
                                                  Capability::AutomationTests, Capability::Compilation,
                                                  Capability::Packaging};
inline constexpr PackageNamingRules unreal_package_naming{
    "Unreal", [](const ResolvedBuild &build) {
        return build.target && *build.target == "Unreal" + build::role_label(build.specification.role);
    }};
inline constexpr EngineAdapter unreal_adapter{unreal_provider, unreal_capabilities, unreal_package_naming};

inline const source_control::EditorSource &editor_source(const ResolvedEditorBundle &bundle)
{
    return bundle.source.value().proof.value<source_control::EditorSource>();
}

inline EditorSourceStamp editor_source_stamp(const source_control::EditorSource &source)
{
    return {source.stream_change, source.code_change, SourceProof::capture(source)};
}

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
        evidence.source_proof = SourceProof::capture(snapshot);
        if (snapshot.state == source_control::State::Verified)
        {
            evidence.source_changelist = snapshot.change;
        }
    }

    return evidence;
}

inline std::optional<source_control::Snapshot> package_snapshot(const ResolvedPackageOptions &package)
{
    if (package.source_proof)
    {
        return package.source_proof.value<source_control::Snapshot>();
    }

    return std::nullopt;
}

inline void verify_package_source(const std::filesystem::path &project, const ResolvedPackageOptions &package,
                                  source_control::InspectProject inspect)
{
    if (package.source_revision || package.source_proof)
    {
        const auto current = inspect({project});
        if (current.revision() != package.source_revision || current.perforce != package_snapshot(package))
        {
            throw std::runtime_error("Project source changed after planning the package");
        }

        if (current.perforce && package.strict.value_or(false) &&
            current.perforce->state != source_control::State::Verified)
        {
            throw std::runtime_error(current.perforce->diagnostic);
        }
    }
}

using UnrealProcessContext = platform::ProcessContext;

struct UnrealTools
{
    std::filesystem::path editor, dotnet, automation, root;
    std::optional<source_control::GitWorkspace> git_workspace{};
    source_control::InspectProject project_source{};
    source_control::InspectEngine engine_source{};
};

#ifdef _WIN32
namespace unreal_detail
{
std::pair<artifacts::ZipExport, artifacts::ArchiveVersion> resume_ugs_editor(
    const std::filesystem::path &source_root, const std::filesystem::path &project,
    const ResolvedBuild &editor, const ResolvedEditorBundle &bundle, const std::filesystem::path &output,
    const std::filesystem::path &receipt, std::string_view receipt_pin,
    const std::function<void()> &checkpoint, source_control::InspectEditor inspect);

artifacts::VerifiedProduct build_ugs_editor(const std::filesystem::path &source_root,
                                            const std::filesystem::path &project, const ResolvedBuild &editor,
                                            const ResolvedEditorBundle &bundle,
                                            const std::filesystem::path &output,
                                            const UnrealProcessContext &process,
                                            const std::function<void()> &checkpoint,
                                            source_control::InspectEditor inspect);
} // namespace unreal_detail
#endif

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

struct ResolvedStep;

bool supports_unreal_source_setup(HostTarget host);
UnrealSourcePreparation inspect_unreal_source_setup(const UnrealEngineLifecycle &engine, HostTarget host,
                                                    std::span<const ResolvedStep> steps);
UnrealEngineLifecycle reinspect_unreal_source(const UnrealEngineLifecycle &engine, HostTarget host);
using VerifySourcePrerequisites = std::function<void(const UnrealEngineLifecycle &)>;
void prepare_unreal_source(const UnrealEngineLifecycle &engine, HostTarget host,
                           std::span<const ResolvedStep> steps, std::span<const EngineSetupAction> planned,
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
    engine::LoweredOperation lower(const engine::LowerRequest &request) const override;
    engine::Collection collect(engine::EvidenceKind expected,
                               const engine::CompletedOperation &completed) const override;

    engine::CompletedOperation run(const engine::LowerRequest &request, const engine::Work &work,
                                   std::optional<artifacts::VerifiedProduct> *verified,
                                   const UnrealProcessContext &process) const;

  private:
    UnrealTools tools;
};

EngineAdapter unreal_package_adapter(const std::filesystem::path &root, HostTarget target,
                                     source_control::InspectEngine inspect_source = nullptr);
void validate_unreal_package_output(const std::filesystem::path &project,
                                    const std::filesystem::path &output);
UnrealTools locate(const std::filesystem::path &root, HostTarget target);
UnrealTools locate_program_tools(const std::filesystem::path &root, HostTarget target);
std::vector<std::string> package_arguments(const std::string &project, const std::string &archive,
                                           HostTarget target);
} // namespace dh
