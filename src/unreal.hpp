#pragma once
#include "artifacts.hpp"
#include "unreal_package.hpp"
#include "unreal_targets.hpp"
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
inline constexpr EngineAdapter unreal_adapter{unreal_provider, unreal_capabilities};

struct UnrealProcessContext
{
    std::map<std::string, std::filesystem::path, std::less<>> environment;
    std::function<bool()> cancelled;
};

struct UnrealTools
{
    std::filesystem::path editor, dotnet, automation, root;
};

#ifdef _WIN32
namespace unreal_detail
{
std::pair<artifacts::ZipExport, artifacts::ArchiveVersion> resume_ugs_editor(
    const std::filesystem::path &source_root, const std::filesystem::path &project,
    const ResolvedBuild &editor, const ResolvedEditorBundle &bundle, const std::filesystem::path &output,
    const std::filesystem::path &receipt, std::string_view receipt_pin,
    const std::function<void()> &checkpoint);

artifacts::VerifiedProduct build_ugs_editor(const std::filesystem::path &source_root,
                                            const std::filesystem::path &project, const ResolvedBuild &editor,
                                            const ResolvedEditorBundle &bundle,
                                            const std::filesystem::path &output,
                                            const UnrealProcessContext &process,
                                            const std::function<void()> &checkpoint);
} // namespace unreal_detail
#endif

QualifyBuildTarget unreal_build_target_resolver(
    std::filesystem::path root, std::filesystem::path project, HostTarget host, bool source_setup = false,
    std::optional<UnrealEngineLifecycle> *inspected_engine = nullptr,
    std::optional<source_control::EngineImport> verified_import = {});

struct UnrealSourcePreparation
{
    std::vector<EngineSetupAction> actions;
    std::string blocker;
};

bool supports_unreal_source_setup(HostTarget host);
UnrealSourcePreparation inspect_unreal_source_setup(const UnrealEngineLifecycle &engine, HostTarget host,
                                                    std::span<const ResolvedStep> steps);
UnrealEngineLifecycle reinspect_unreal_source(const UnrealEngineLifecycle &engine, HostTarget host);
using VerifySourcePrerequisites = std::function<void(const UnrealEngineLifecycle &)>;
void prepare_unreal_source(const UnrealEngineLifecycle &engine, HostTarget host,
                           std::span<const ResolvedStep> steps, std::span<const EngineSetupAction> planned,
                           const std::filesystem::path &output, const UnrealProcessContext &process,
                           const VerifySourcePrerequisites &verify_prerequisites);
EngineAdapter unreal_package_adapter(const std::filesystem::path &root, HostTarget target);
void validate_unreal_package_output(const std::filesystem::path &project,
                                    const std::filesystem::path &output);
UnrealTools locate(const std::filesystem::path &root, HostTarget target);
UnrealTools locate_program_tools(const std::filesystem::path &root, HostTarget target);
std::vector<std::string> package_arguments(const std::string &project, const std::string &archive,
                                           HostTarget target);
int execute(const UnrealTools &tools, const ResolvedStep &step, HostTarget target,
            const std::filesystem::path &project, const std::filesystem::path &output,
            std::optional<artifacts::VerifiedProduct> *verified = nullptr,
            const UnrealProcessContext &process = {});
} // namespace dh
