#pragma once

#include "unreal.hpp"
#include <darkhephy/source_evidence/git_revision.hpp>
#include <functional>
#include <span>

namespace dh::unreal_detail
{
source_control::GitRevisionView pinned_revision();
std::optional<source_control::EngineImport> inspect_p4_engine(const std::filesystem::path &root);
source_control::EditorSource inspect_ugs_source(const std::filesystem::path &project,
                                                const std::filesystem::path &root);
std::string source_package_label();
std::string utf8(const std::filesystem::path &path);
std::filesystem::path editor_path(const std::filesystem::path &root, HostTarget host);
std::filesystem::path editor_command_path(const std::filesystem::path &root, HostTarget host);
std::filesystem::path automation_tool_path(const std::filesystem::path &root);
std::filesystem::path build_tool_path(const std::filesystem::path &root);
bool automation_scripts_available(const std::filesystem::path &automation);
std::string_view build_platform_name(HostTarget host);
std::vector<std::string> build_arguments(const UnrealTools &tools, const ResolvedBuild &build,
                                         HostTarget host, const std::filesystem::path &project,
                                         const std::filesystem::path &manifest);
engine::CompletedOperation compile(const UnrealTools &tools, const engine::BoundOperation &step,
                                   HostTarget host, const std::filesystem::path &project,
                                   const std::filesystem::path &output, const UnrealProcessContext &process);
std::vector<std::filesystem::path> bundled_dotnet_hosts(const std::filesystem::path &root, HostTarget host);
using platform::ProcessOutput;

void check_package_variant(const build::BuildSpecification &spec, const ResolvedPackageOptions &options);
engine::CompletedOperation run_package_variant(const UnrealTools &tools, const ResolvedBuild &variant,
                                               const ResolvedPackageOptions &options, HostTarget host,
                                               const std::filesystem::path &project,
                                               const std::filesystem::path &output,
                                               const UnrealProcessContext &process);
engine::CompletedOperation legacy_package_result(int exit_code, const engine::LowerRequest &request);

int launch(const std::filesystem::path &exe, const std::vector<std::string> &args,
           const UnrealProcessContext &context, const std::filesystem::path &log = {},
           unsigned timeout_ms = 0, const std::filesystem::path &working_directory = {},
           std::string_view windows_command_tail = {}, ProcessOutput output = ProcessOutput::Inherit,
           std::span<std::byte> private_response = {}, bool allow_empty_response = false,
           const std::filesystem::path &private_input = {});
std::vector<std::string> package_variant_arguments(const ResolvedBuild &build, HostTarget host,
                                                   const std::filesystem::path &project,
                                                   const std::filesystem::path &stage,
                                                   const std::filesystem::path &archive = {});
engine::CompletedOperation package_selected(const std::filesystem::path &engine_root, HostTarget target,
                                            const ResolvedBuild &variant,
                                            const ResolvedPackageOptions &options,
                                            const std::filesystem::path &source,
                                            const std::filesystem::path &output,
                                            std::optional<artifacts::VerifiedProduct> *verified,
                                            const UnrealProcessContext &context);

#ifdef _WIN32
bool ugs_editor_payload_path(const std::filesystem::path &path, const std::filesystem::path &project_dir);

std::pair<artifacts::ZipExport, artifacts::ArchiveVersion> resume_ugs_application(
    const std::filesystem::path &root, artifacts::UgsChannel channel, const std::filesystem::path &output,
    const std::filesystem::path &receipt, std::string_view receipt_pin,
    const std::function<void()> &checkpoint);

std::pair<artifacts::ZipExport, artifacts::ArchiveVersion> build_ugs_application(
    const std::filesystem::path &root, artifacts::UgsChannel channel, const std::filesystem::path &output,
    const UnrealProcessContext &process, const std::function<void()> &checkpoint);

struct NetFxRegistration
{
    std::filesystem::path root;
    std::string_view location;
};

struct NetFxRegistry
{
    std::function<std::vector<std::string>()> versions;
    std::function<std::optional<NetFxRegistration>(std::string_view)> registration;
};

environment::Observation inspect_netfx_sdk(const std::filesystem::path &auto_sdk,
                                           const NetFxRegistry &registry);

#endif
} // namespace dh::unreal_detail
