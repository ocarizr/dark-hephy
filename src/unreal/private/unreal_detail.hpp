#pragma once

#include "darkhephy/unreal/unreal.hpp"
#include "darkhephy/unreal/unreal_ugs.hpp"
#include <darkhephy/source_evidence/git_revision.hpp>
#include <functional>
#include <span>

namespace dh::unreal_detail
{
std::string source_package_label();
std::string utf8(const std::filesystem::path &path);
std::string build_graph_attribute(std::string_view value);
void write_git_workspace(std::ostream &report, const std::optional<source_control::GitWorkspace> &workspace);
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

engine::Invocation editor_command(const UnrealTools &tools, const engine::LowerRequest &request, bool smoke);
engine::CompletedOperation read_smoke_evidence(int exit_code, const std::filesystem::path &output);
void prefix_uat_arguments(const UnrealTools &tools, const std::filesystem::path &saved,
                          const std::filesystem::path &logs, std::vector<std::string> &args);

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
engine::CompletedOperation package_selected(const UnrealTools &selected_tools, HostTarget target,
                                            const ResolvedBuild &variant,
                                            const ResolvedPackageOptions &options,
                                            const std::filesystem::path &source,
                                            const std::filesystem::path &output,
                                            std::optional<artifacts::VerifiedProduct> *verified,
                                            const UnrealProcessContext &context);

#ifdef _WIN32
void run_tool(const std::filesystem::path &exe, const std::vector<std::string> &args,
              const std::filesystem::path &work, const std::filesystem::path &log,
              const UnrealProcessContext &process);
void prepare_ugs_dependencies(const std::filesystem::path &root, const std::filesystem::path &work,
                              const std::filesystem::path &log, const UnrealProcessContext &process);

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
