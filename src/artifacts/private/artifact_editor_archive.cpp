#include "artifact_manifest.hpp"
#include "darkhephy/platform_contracts/legacy/paths.hpp"
#include <darkhephy/artifacts/verified_archive.hpp>
#include <darkhephy/models/json.hpp>
#include <stdexcept>

namespace dh::artifacts
{
ArchiveVersion editor_archive_version(const VerifiedEditorArchive &entry,
                                      const std::function<void()> &checkpoint)
{
    const auto &manifest = entry.product.manifest();
    if (verify_zip(entry.archive.path, manifest.files, checkpoint) != entry.archive.archive)
    {
        throw std::invalid_argument("UGS archive no longer matches its verified inventory");
    }

    return editor_archive_version(manifest, entry.archive);
}

ArchiveVersion editor_archive_version(const Manifest &manifest, const ZipExport &archive)
{
    if (!std::holds_alternative<EditorBundle>(manifest.product) || !manifest.origin.editor_code_changelist ||
        !manifest.origin.build || !manifest.logical_name ||
        archive.path.filename() != from_utf8(zip_filename(*manifest.logical_name)) ||
        content_identity(manifest) != archive.content)
    {
        throw std::invalid_argument("UGS archive or version provenance is incomplete or conflicts");
    }

    const auto &origin = manifest.origin;
    const auto &build = *origin.build;
    constexpr auto unavailable = "UGS archive evidence requires Windows";
    require_artifact_host(unavailable);
    const auto channel = json_string(*manifest.logical_name) + json_string(origin.project.value_or("")) +
                         json_string(origin.editor_stream_sha256.value_or("")) + json_string(build.engine) +
                         json_string(build::role_name(build.role)) +
                         json_string(build::configuration_name(build.configuration)) +
                         json_string(build::platform_name(build.platform)) +
                         json_string(build::architecture_name(build.architecture)) +
                         json_string(build.target.value_or(""));
    return {*origin.editor_code_changelist, origin.source_changelist,
            hash_artifact_text(channel, unavailable),
            hash_artifact_text(origin.editor_inputs_sha256.value_or("") +
                                   origin.engine_import_sha256.value_or(""),
                               unavailable)};
}

EditorArchiveDecision archive_update(const ArchiveVersion &candidate,
                                     const std::optional<ArchiveVersion> &previous)
{
    if (!previous)
    {
        return EditorArchiveDecision::Publish;
    }

    if (candidate.channel_sha256 != previous->channel_sha256 || candidate.code_change < previous->code_change)
    {
        throw std::invalid_argument("UGS archive belongs to a different channel or would downgrade it");
    }

    if (candidate.code_change > previous->code_change)
    {
        return !candidate.project_change && candidate.inputs_sha256 == previous->inputs_sha256
                   ? EditorArchiveDecision::Reuse
                   : EditorArchiveDecision::Publish;
    }

    if (candidate.inputs_sha256 != previous->inputs_sha256)
    {
        throw std::invalid_argument("UGS archives disagree about inputs for the same code changelist");
    }

    return EditorArchiveDecision::Reuse;
}

EditorArchiveDecision editor_archive_update(const VerifiedEditorArchive &candidate,
                                            const std::optional<VerifiedEditorArchive> &previous,
                                            const std::function<void()> &checkpoint)
{
    const auto next = editor_archive_version(candidate, checkpoint);
    return archive_update(next, previous ? std::optional(editor_archive_version(*previous, checkpoint))
                                         : std::nullopt);
}
} // namespace dh::artifacts
