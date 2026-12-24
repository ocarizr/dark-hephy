#pragma once

#include <application/command_ports.hpp>
#include <iosfwd>

namespace dh::cli
{
application::RunReports run_reports(std::ostream &, std::ostream &);
using application::EngineLifecycleReport;
using application::PublicationReport;

Result<void> print_check(std::ostream &, const application::CheckReport &);
Result<void> print_content_policy(std::ostream &, const ResolvedContentPolicy &, bool has_scenes, bool json);
Result<void> print_package_options(std::ostream &, const ResolvedPackageOptions &);
Result<void> print_dependency(std::ostream &, const DependencyInspection &);
Result<void> print_environment(std::ostream &, const EnvironmentPlan &, bool json);
Result<void> print_setup(std::ostream &, const EnvironmentPlan &, bool json, bool administrator);
Result<void> print_engine_lifecycle(std::ostream &, const EngineLifecycleReport &, bool json);
Result<void> print_project_source(std::ostream &, const SourceSnapshot &, bool json);
Result<void> print_project_source(std::ostream &, const GitWorkspace &, bool json);
Result<void> print_build(std::ostream &, const ResolvedBuild &, bool json);
Result<void> print_source(std::ostream &, const SourceSnapshot *, const GitWorkspace *, bool json);
Result<void> print_plan(std::ostream &, const ResolvedPlan &, const PublicationReport &, bool json,
                        const EngineLifecycleReport *, const SourceSnapshot *, bool administrator,
                        const GitWorkspace *workspace = nullptr);
Result<void> doctor_workflow(std::ostream &, const ResolvedPlan &, const PublicationReport &, bool json,
                             const EngineLifecycleReport *, const SourceSnapshot *, bool administrator,
                             const GitWorkspace *workspace = nullptr);
Result<void> print_machine_result(std::ostream &, const provisioning::MachineInstallResult &);
Result<void> print_machine_install(std::ostream &, const provisioning::MachineInstallAction &,
                                   const provisioning::MachineInstallResult &);
} // namespace dh::cli
