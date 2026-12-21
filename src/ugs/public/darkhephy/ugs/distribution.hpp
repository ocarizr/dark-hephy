#pragma once

#include <darkhephy/artifacts/artifact_options.hpp>
#include <darkhephy/artifacts/verified_archive.hpp>
#include <darkhephy/engine_contracts/binding.hpp>
#include <darkhephy/platform_contracts/process.hpp>
#include <darkhephy/source_evidence/source_query.hpp>

namespace dh::ugs
{
using Checkpoint = std::function<void()>;

struct Archive
{
    artifacts::ZipExport zip;
    artifacts::ArchiveVersion version;
};

using EditorPayloadPath = bool (*)(const std::filesystem::path &path,
                                   const std::filesystem::path &project_directory);

struct EditorPorts
{
    source_control::InspectBoundEditor inspect;
    EditorPayloadPath eligible;
    build::Identity (*identity)(const ResolvedBuild &, std::int64_t code_change);
    artifacts::VerifiedProduct (*build)(const std::filesystem::path &root,
                                        const std::filesystem::path &project, const ResolvedBuild &editor,
                                        const ResolvedEditorBundle &bundle,
                                        const std::filesystem::path &output,
                                        const platform::ProcessContext &process, const Checkpoint &checkpoint,
                                        source_control::InspectBoundEditor inspect);
};

struct EditorExport
{
    artifacts::ZipExport archive;
    std::optional<artifacts::ArchiveVersion> version;
};

Archive resume_editor(const std::filesystem::path &source_root, const std::filesystem::path &project,
                      const ResolvedBuild &editor, const ResolvedEditorBundle &bundle,
                      const std::filesystem::path &output, const std::filesystem::path &receipt,
                      std::string_view receipt_pin, const Checkpoint &checkpoint, const EditorPorts &ports);

EditorExport export_editor(const std::filesystem::path &root, const std::filesystem::path &project,
                           const ResolvedEditorBundle &bundle, const std::filesystem::path &output,
                           const artifacts::VerifiedProduct &verified, bool prepare_publication,
                           const Checkpoint &checkpoint, source_control::InspectBoundEditor inspect);

using BuildApplication = void (*)(const std::filesystem::path &root, const std::filesystem::path &work,
                                  const std::filesystem::path &output, const std::string &version);

struct ApplicationPorts
{
    source_control::GitRevisionView revision;
    source_control::MaterializeUgsApplication materialize;
    BuildApplication build;
};

Archive resume_application(const std::filesystem::path &root, artifacts::UgsChannel channel,
                           const std::filesystem::path &output, const std::filesystem::path &receipt,
                           std::string_view receipt_pin, const Checkpoint &checkpoint,
                           const ApplicationPorts &ports);
Archive build_application(const std::filesystem::path &root, artifacts::UgsChannel channel,
                          const std::filesystem::path &output, const Checkpoint &checkpoint,
                          const ApplicationPorts &ports);

using PublishArchive = std::string (*)(std::string_view destination, const artifacts::ZipExport &archive,
                                       const artifacts::ArchiveVersion &version,
                                       const std::filesystem::path &output, const Checkpoint &checkpoint);

std::filesystem::path publish_archive(std::string_view destination, const artifacts::ZipExport &archive,
                                      const artifacts::ArchiveVersion &version,
                                      const std::filesystem::path &output, const Checkpoint &checkpoint,
                                      PublishArchive publish);
} // namespace dh::ugs
