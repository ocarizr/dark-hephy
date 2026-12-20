#pragma once

#include "darkhephy/application/application_commands.hpp"
#include <iosfwd>

namespace dh::cli
{
application::RunReports run_reports(std::ostream &, std::ostream &);
using application::EngineLifecycleReport;
using application::PublicationReport;

void print_content_policy(std::ostream &, const ResolvedContentPolicy &, bool has_scenes, bool json);
void print_package_options(std::ostream &, const ResolvedPackageOptions &);
void print_dependency(std::ostream &, const DependencyInspection &);
void print_environment(std::ostream &, const EnvironmentPlan &, bool json);
void print_setup(std::ostream &, const EnvironmentPlan &, bool json, bool administrator);
void print_engine_lifecycle(std::ostream &, const EngineLifecycleReport &, bool json);
void print_project_source(std::ostream &, const SourceSnapshot &, bool json);
void print_project_source(std::ostream &, const GitWorkspace &, bool json);
void print_plan(std::ostream &, const ResolvedPlan &, const PublicationReport &, bool json,
                const EngineLifecycleReport *, const SourceSnapshot *, bool administrator,
                const GitWorkspace *workspace = nullptr);
void doctor_workflow(std::ostream &, const ResolvedPlan &, const PublicationReport &, bool json,
                     const EngineLifecycleReport *, const SourceSnapshot *, bool administrator,
                     const GitWorkspace *workspace = nullptr);
void print_machine_result(std::ostream &, const provisioning::MachineInstallResult &);
void print_machine_install(std::ostream &, const provisioning::MachineInstallAction &,
                           const provisioning::MachineInstallResult &);
} // namespace dh::cli
