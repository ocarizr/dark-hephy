#include "manifest_encoding.hpp"
#include <artifacts/publication_compatibility.hpp>
#include <models/json.hpp>
#include <platform_contracts/legacy/paths.hpp>
#include <result/throwing_boundary.hpp>
#include <stdexcept>

namespace dh::artifacts
{
class ToolBundleStage
{
  public:
    static VerifiedProduct qualify(Manifest manifest, const std::filesystem::path &stage)
    {
        if (!std::holds_alternative<ToolBundle>(manifest.product))
        {
            throw std::invalid_argument("A tool archive requires a ToolBundle manifest");
        }

        validate_manifest(manifest);
        return VerifiedProduct(std::move(manifest), stage, false, {});
    }
};

ZipExport export_tool_zip(Manifest manifest, const std::filesystem::path &stage,
                          const std::filesystem::path &directory, const std::function<void()> &checkpoint)
{
    return export_zip(ToolBundleStage::qualify(std::move(manifest), stage), directory, checkpoint);
}

Origin editor_origin(const std::filesystem::path &relative, build::Identity identity,
                     const EditorSourceEvidence &source, std::optional<std::string> revision,
                     std::optional<std::int64_t> change, std::optional<std::int64_t> code,
                     std::int64_t stream)
{
    return {.project = path_utf8(relative.stem()),
            .build = std::move(identity),
            .engine_revision = source.engine.revision,
            .source_provider = artifacts::SourceProvider::Perforce,
            .source_revision = std::move(revision),
            .source_changelist = change,
            .source_code_changelist = code,
            .engine_import_changelist = source.engine.change,
            .engine_import_sha256 = source.engine.attestation_sha256,
            .engine_build_changelist = source.code_change,
            .stream_changelist = stream,
            .editor_code_changelist = source.code_change,
            .editor_stream_sha256 = artifacts::sha256(source.branch),
            .editor_inputs_sha256 = source.build_inputs_sha256};
}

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
    const auto channel =
        json_string(*manifest.logical_name) + json_string(origin.project.value_or("")) +
        json_string(origin.editor_stream_sha256.value_or("")) + json_string(build.engine) +
        json_string(dh::legacy::value_or_throw(build::role_name(build.role))) +
        json_string(dh::legacy::value_or_throw(build::configuration_name(build.configuration))) +
        json_string(dh::legacy::value_or_throw(build::platform_name(build.platform))) +
        json_string(dh::legacy::value_or_throw(build::architecture_name(build.architecture))) +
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
