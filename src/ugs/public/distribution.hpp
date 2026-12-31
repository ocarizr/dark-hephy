#pragma once

#include <artifacts/models/publication_options.hpp>
#include <artifacts/verified_archive.hpp>
#include <engine_contracts/binding.hpp>
#include <platform_contracts/process.hpp>
#include <source_evidence/query.hpp>

namespace dh::ugs
{
using Checkpoint = std::function<Result<void>()>;

struct ResumeReceipt
{
    std::string path_utf8;
    std::string pin;

    Result<std::filesystem::path> path() const;
};

Result<std::optional<ResumeReceipt>> select_resume_receipt(std::optional<std::string> receipt,
                                                           std::optional<std::string> pin);

struct Archive
{
    artifacts::ZipExport zip;
    artifacts::ArchiveVersion version;
};

using EditorPayloadPath = Result<bool> (*)(const std::filesystem::path &path,
                                           const std::filesystem::path &project_directory);

struct EditorPorts
{
    source_control::InspectBoundEditor inspect;
    EditorPayloadPath eligible;
    Result<build::Identity> (*identity)(const ResolvedBuild &, std::int64_t code_change);
    Result<artifacts::VerifiedProduct> (*build)(
        const std::filesystem::path &root, const std::filesystem::path &project, const ResolvedBuild &editor,
        const ResolvedEditorBundle &bundle, const std::filesystem::path &output,
        const platform::ProcessContext &process, const Checkpoint &checkpoint,
        source_control::InspectBoundEditor inspect);
};

struct EditorExport
{
    artifacts::ZipExport archive;
    std::optional<artifacts::ArchiveVersion> version;
};

Result<Archive> resume_editor(const std::filesystem::path &source_root, const std::filesystem::path &project,
                              const ResolvedBuild &editor, const ResolvedEditorBundle &bundle,
                              const std::filesystem::path &output, const std::filesystem::path &receipt,
                              std::string_view receipt_pin, const Checkpoint &checkpoint,
                              const EditorPorts &ports);

Result<EditorExport> export_editor(const std::filesystem::path &root, const std::filesystem::path &project,
                                   const ResolvedEditorBundle &bundle, const std::filesystem::path &output,
                                   const artifacts::VerifiedProduct &verified, bool prepare_publication,
                                   const Checkpoint &checkpoint, source_control::InspectBoundEditor inspect);

using BuildApplication = Result<void> (*)(const std::filesystem::path &root,
                                          const std::filesystem::path &work,
                                          const std::filesystem::path &output, const std::string &version);

struct ApplicationPorts
{
    source_control::GitRevisionView revision;
    source_control::MaterializeUgsApplication materialize;
    BuildApplication build;
};

Result<Archive> resume_application(const std::filesystem::path &root, artifacts::UgsChannel channel,
                                   const std::filesystem::path &output, const std::filesystem::path &receipt,
                                   std::string_view receipt_pin, const Checkpoint &checkpoint,
                                   const ApplicationPorts &ports);
Result<Archive> build_application(const std::filesystem::path &root, artifacts::UgsChannel channel,
                                  const std::filesystem::path &output, const Checkpoint &checkpoint,
                                  const ApplicationPorts &ports);

using PublishArchive = Result<std::string> (*)(std::string_view destination,
                                               const artifacts::ZipExport &archive,
                                               const artifacts::ArchiveVersion &version,
                                               const std::filesystem::path &output,
                                               const Checkpoint &checkpoint);

Result<std::filesystem::path> publish_archive(std::string_view destination,
                                              const artifacts::ZipExport &archive,
                                              const artifacts::ArchiveVersion &version,
                                              const std::filesystem::path &output,
                                              const Checkpoint &checkpoint, PublishArchive publish);
} // namespace dh::ugs
