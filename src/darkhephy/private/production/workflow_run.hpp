#pragma once

#include "environment_run.hpp"
#include "workflow_runtime.hpp"

namespace dh::production
{
class WorkflowRun
{
  public:
    WorkflowRun(const WorkflowOptions &, const Definition &, const ResolvedPlan &, const Destinations &,
                const OperatorProfile &, const UnrealEngineLifecycle *);
    application::Outcome execute();

  private:
    void locate_engine();
    void select_output();
    bool overlaps_worker_files(const fs::path &) const;
    void validate_directory_store(const fs::path &store, const fs::path &project) const;
    void validate_publications();
    void validate_publication(const ResolvedStep &, size_t ordinal);
    void validate_directory_publication(const PublishEffect &, size_t ordinal) const;
    EnvironmentInspection inspect_source() const;
    void prepare_output();
    void qualify_step(const ResolvedStep &);
    void before_step() const;
    int perform_secret(execution::Step &);
    int publish_editor_archive(const ArchiveBinding &, size_t index);
    int perform_editor(execution::Step &);
    std::optional<int> perform_editor_build(execution::Step &);
    void prepare_editor_resume();
    void publish_http(const PublishEffect &, const OperatorProfile &, size_t index,
                      const artifacts::VerifiedProduct &, const artifacts::ZipExport &);
    int perform_publish(execution::Step &);
    int perform_engine(execution::Step &);
    void verify(const EnvironmentPlan &);
    void prepare_source(const EnvironmentPlan &, EnvironmentRunReport &);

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
    std::map<size_t, std::pair<artifacts::ZipExport, artifacts::ArchiveVersion>> editor_archives;
    std::optional<std::string> resume_receipt;
    std::optional<std::string> resume_pin;
};
} // namespace dh::production
