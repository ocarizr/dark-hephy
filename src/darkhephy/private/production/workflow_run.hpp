#pragma once

#include "production/environment_run.hpp"
#include "production/workflow_runtime.hpp"

namespace dh::production
{
class WorkflowRun
{
  public:
    WorkflowRun(const WorkflowOptions &, const Definition &, const ResolvedPlan &, const Destinations &,
                const OperatorProfile &, const UnrealEngineLifecycle *);
    Result<application::Outcome> execute();

  private:
    Result<void> locate_engine();
    Result<void> select_output();
    Result<bool> overlaps_worker_files(const fs::path &) const;
    Result<void> validate_directory_store(const fs::path &store, const fs::path &project) const;
    Result<void> validate_publications();
    Result<void> validate_publication(const ResolvedStep &, size_t ordinal);
    Result<void> validate_directory_publication(const PublishEffect &, size_t ordinal) const;
    Result<EnvironmentInspection> inspect_source() const;
    Result<void> prepare_output();
    Result<void> qualify_step(const ResolvedStep &);
    Result<void> before_step() const;
    Result<int> perform_secret(execution::Step &);
    Result<int> publish_editor_archive(const ArchiveBinding &, size_t index);
    Result<int> perform_editor(execution::Step &);
    Result<std::optional<int>> perform_editor_build(execution::Step &);
    Result<void> prepare_editor_resume();
    Result<void> publish_http(const PublishEffect &, const OperatorProfile &, size_t index,
                              const artifacts::VerifiedProduct &, const artifacts::ZipExport &);
    Result<int> perform_publish(execution::Step &);
    Result<int> perform_engine(execution::Step &);
    Result<void> verify(const EnvironmentPlan &);
    Result<void> prepare_source(const EnvironmentPlan &, EnvironmentRunReport &);

    Result<void> verify_worker_environment(const EnvironmentPlan &, EnvironmentRunReport &);
    Result<void> refresh_engine();
    Result<void> verify_engine_step_source(const ResolvedStep &);
    Result<void> retain_product(const ResolvedStep &, size_t, const fs::path &,
                                std::optional<artifacts::VerifiedProduct>);
    Result<artifacts::Receipt> publish_smb(
        const PublishEffect &, const StoreResource &, OperatorProfile &, size_t,
        const std::function<Result<artifacts::Receipt>(const fs::path &)> &);
    Result<void> prepare_engine_step(const ResolvedStep &);
    Result<void> verify_perforce_output() const;
    Result<artifacts::Receipt> publish_directory(const PublishEffect &, const StoreResource &,
                                                 OperatorProfile &, size_t,
                                                 const artifacts::VerifiedProduct &,
                                                 const artifacts::ZipExport *);
    Result<void> validate_smb_destination(const fs::path &destination, const fs::path &project,
                                          const fs::path &git, const fs::path &worker_state) const;

    const WorkflowOptions &o;
    const Definition &file;
    const ResolvedPlan &plan;
    const Destinations &destinations;
    const OperatorProfile &operator_profile;
    const UnrealEngineLifecycle *source_engine;
    const EnvironmentPlan &environment;
    std::optional<InstalledUnreal> installed;
    bool has_engine_steps = false;
    bool isolated_ugs = false;
    fs::path out;
    fs::path resolved_out;
    fs::path dependency_root;
    std::map<std::string, fs::path, std::less<>> resolved_publication_paths;
    std::map<size_t, std::optional<artifacts::VerifiedProduct>> publication_products;
    std::map<size_t, artifacts::ZipExport> publication_exports;
    UnrealProcessContext process;
    std::map<size_t, artifacts::VerifiedProduct> editor_builds;
    std::map<size_t, ugs::Archive> editor_archives;
    std::optional<std::string> resume_receipt;
    std::optional<std::string> resume_pin;
};
} // namespace dh::production
