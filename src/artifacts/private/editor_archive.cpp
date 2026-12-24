#include "manifest_encoding.hpp"
#include <artifacts/publication_compatibility.hpp>
#include <models/json.hpp>
#include <platform_contracts/paths.hpp>

namespace dh::artifacts
{
class ToolBundleStage
{
  public:
    static Result<VerifiedProduct> qualify(Manifest manifest, const std::filesystem::path &stage)
    {
        if (!std::holds_alternative<ToolBundle>(manifest.product))
        {
            return Result<VerifiedProduct>::failure(
                {ErrorCode::InvalidInput, "A tool archive requires a ToolBundle manifest"});
        }

        auto valid = validate_manifest(manifest);
        if (auto *error = valid.error_if())
        {
            return Result<VerifiedProduct>::failure(std::move(*error));
        }

        return Result<VerifiedProduct>::success(VerifiedProduct(std::move(manifest), stage, false, {}));
    }
};

Result<ZipExport> export_tool_zip(Manifest manifest, const std::filesystem::path &stage,
                                  const std::filesystem::path &directory,
                                  const std::function<Result<void>()> &checkpoint)
{
    auto product = ToolBundleStage::qualify(std::move(manifest), stage);
    if (auto *error = product.error_if())
    {
        return Result<ZipExport>::failure(std::move(*error));
    }

    return export_zip(*product.value_if(), directory, checkpoint);
}

Result<Origin> editor_origin(const std::filesystem::path &relative, build::Identity identity,
                             const EditorSourceEvidence &source, std::optional<std::string> revision,
                             std::optional<std::int64_t> change, std::optional<std::int64_t> code,
                             std::int64_t stream)
{
    auto project = platform::path_to_utf8(relative.stem());
    if (auto *error = project.error_if())
    {
        return Result<Origin>::failure(std::move(*error));
    }

    auto branch = artifacts::sha256(source.branch);
    if (auto *error = branch.error_if())
    {
        return Result<Origin>::failure(std::move(*error));
    }

    return Result<Origin>::success(Origin{.project = std::move(*project.value_if()),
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
                                          .editor_stream_sha256 = std::move(*branch.value_if()),
                                          .editor_inputs_sha256 = source.build_inputs_sha256});
}

Result<ArchiveVersion> editor_archive_version(const VerifiedEditorArchive &entry,
                                              const std::function<Result<void>()> &checkpoint)
{
    const auto &manifest = entry.product.manifest();
    auto measured = verify_zip(entry.archive.path, manifest.files, checkpoint);
    if (auto *error = measured.error_if())
    {
        return Result<ArchiveVersion>::failure(std::move(*error));
    }

    if (*measured.value_if() != entry.archive.archive)
    {
        return Result<ArchiveVersion>::failure(
            {ErrorCode::InvalidInput, "UGS archive no longer matches its verified inventory"});
    }

    return editor_archive_version(manifest, entry.archive);
}

namespace
{
Result<std::string> editor_channel(const Manifest &manifest)
{
    const auto &origin = manifest.origin;
    const auto &build = *origin.build;
    constexpr auto unavailable = "UGS archive evidence requires Windows";
    auto host = require_artifact_host(unavailable);
    if (auto *error = host.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto role = build::role_name(build.role);
    if (auto *error = role.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto configuration = build::configuration_name(build.configuration);
    if (auto *error = configuration.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto platform = build::platform_name(build.platform);
    if (auto *error = platform.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto architecture = build::architecture_name(build.architecture);
    if (auto *error = architecture.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    const auto channel = json_string(*manifest.logical_name) + json_string(origin.project.value_or("")) +
                         json_string(origin.editor_stream_sha256.value_or("")) + json_string(build.engine) +
                         json_string(*role.value_if()) + json_string(*configuration.value_if()) +
                         json_string(*platform.value_if()) + json_string(*architecture.value_if()) +
                         json_string(build.target.value_or(""));
    return hash_artifact_text(channel, unavailable);
}
} // namespace

Result<ArchiveVersion> editor_archive_version(const Manifest &manifest, const ZipExport &archive)
{
    constexpr auto conflict = "UGS archive or version provenance is incomplete or conflicts";
    if (!std::holds_alternative<EditorBundle>(manifest.product) || !manifest.origin.editor_code_changelist ||
        !manifest.origin.build || !manifest.logical_name)
    {
        return Result<ArchiveVersion>::failure({ErrorCode::InvalidInput, conflict});
    }

    auto filename = zip_filename(*manifest.logical_name);
    if (auto *error = filename.error_if())
    {
        return Result<ArchiveVersion>::failure(std::move(*error));
    }

    auto decoded = platform::path_from_utf8(*filename.value_if());
    if (auto *error = decoded.error_if())
    {
        return Result<ArchiveVersion>::failure(std::move(*error));
    }

    if (archive.path.filename() != *decoded.value_if())
    {
        return Result<ArchiveVersion>::failure({ErrorCode::InvalidInput, conflict});
    }

    auto content = content_identity(manifest);
    if (auto *error = content.error_if())
    {
        return Result<ArchiveVersion>::failure(std::move(*error));
    }

    if (*content.value_if() != archive.content)
    {
        return Result<ArchiveVersion>::failure({ErrorCode::InvalidInput, conflict});
    }

    const auto &origin = manifest.origin;
    constexpr auto unavailable = "UGS archive evidence requires Windows";
    auto channel_hash = editor_channel(manifest);
    if (auto *error = channel_hash.error_if())
    {
        return Result<ArchiveVersion>::failure(std::move(*error));
    }

    auto inputs_hash = hash_artifact_text(
        origin.editor_inputs_sha256.value_or("") + origin.engine_import_sha256.value_or(""), unavailable);
    if (auto *error = inputs_hash.error_if())
    {
        return Result<ArchiveVersion>::failure(std::move(*error));
    }

    return Result<ArchiveVersion>::success(
        ArchiveVersion{*origin.editor_code_changelist, origin.source_changelist,
                       std::move(*channel_hash.value_if()), std::move(*inputs_hash.value_if())});
}

Result<EditorArchiveDecision> archive_update(const ArchiveVersion &candidate,
                                             const std::optional<ArchiveVersion> &previous)
{
    if (!previous)
    {
        return Result<EditorArchiveDecision>::success(EditorArchiveDecision::Publish);
    }

    if (candidate.channel_sha256 != previous->channel_sha256 || candidate.code_change < previous->code_change)
    {
        return Result<EditorArchiveDecision>::failure(
            {ErrorCode::InvalidInput, "UGS archive belongs to a different channel or would downgrade it"});
    }

    if (candidate.code_change > previous->code_change)
    {
        return Result<EditorArchiveDecision>::success(!candidate.project_change && candidate.inputs_sha256 ==
                                                                                       previous->inputs_sha256
                                                          ? EditorArchiveDecision::Reuse
                                                          : EditorArchiveDecision::Publish);
    }

    if (candidate.inputs_sha256 != previous->inputs_sha256)
    {
        return Result<EditorArchiveDecision>::failure(
            {ErrorCode::InvalidInput, "UGS archives disagree about inputs for the same code changelist"});
    }

    return Result<EditorArchiveDecision>::success(EditorArchiveDecision::Reuse);
}

Result<EditorArchiveDecision> editor_archive_update(const VerifiedEditorArchive &candidate,
                                                    const std::optional<VerifiedEditorArchive> &previous,
                                                    const std::function<Result<void>()> &checkpoint)
{
    auto next = editor_archive_version(candidate, checkpoint);
    if (auto *error = next.error_if())
    {
        return Result<EditorArchiveDecision>::failure(std::move(*error));
    }

    if (!previous)
    {
        return archive_update(*next.value_if(), std::nullopt);
    }

    auto prior = editor_archive_version(*previous, checkpoint);
    if (auto *error = prior.error_if())
    {
        return Result<EditorArchiveDecision>::failure(std::move(*error));
    }

    return archive_update(*next.value_if(), *prior.value_if());
}
} // namespace dh::artifacts
