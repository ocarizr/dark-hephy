#include "distribution_detail.hpp"
#include <artifacts/publication_compatibility.hpp>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/publication_paths.hpp>

namespace dh::ugs
{
using namespace detail;

namespace
{
constexpr auto missing_string = "Missing string in UGS target or module metadata: ";
constexpr auto marker_path = "Engine/Build/PrecompiledBinaries.txt";
constexpr auto conflict = "Retained UGS Editor receipt conflicts with the verified inputs";

Result<bool> matches_editor_project(const json::Fields &fields, const source_control::EditorSource &source,
                                    std::string_view name, std::uint64_t project_cl, std::uint64_t stream_cl)
{
    auto schema = receipt_number(fields, "schema");
    if (auto *error = schema.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    if (*schema.value_if() != 1)
    {
        return Result<bool>::success(false);
    }

    auto matching = json::match_string_fields(fields,
                                              {{"product", "editor_bundle"},
                                               {"format", "ugs"},
                                               {"name", name},
                                               {"source_provider", "perforce"},
                                               {"source_revision", std::to_string(project_cl)}},
                                              missing_string);
    if (!matching || !*matching.value_if())
    {
        return matching;
    }

    if (project_cl == 0 || project_cl > stream_cl || !source.project.change ||
        project_cl > static_cast<std::uint64_t>(*source.project.change) ||
        stream_cl > static_cast<std::uint64_t>(source.stream_change) ||
        stream_cl < static_cast<std::uint64_t>(source.code_change))
    {
        return Result<bool>::success(false);
    }

    auto code = receipt_number(fields, "editor_code_changelist");
    if (auto *error = code.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    if (*code.value_if() != static_cast<std::uint64_t>(source.code_change))
    {
        return Result<bool>::success(false);
    }

    auto engine = receipt_number(fields, "engine_build_changelist");
    if (auto *error = engine.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    return Result<bool>::success(*engine.value_if() == static_cast<std::uint64_t>(source.code_change));
}

Result<bool> matches_editor_import(const json::Fields &fields, const source_control::EditorSource &source,
                                   std::string_view stream_hash)
{
    auto change = receipt_number(fields, "engine_import_changelist");
    if (auto *error = change.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    if (*change.value_if() != static_cast<std::uint64_t>(source.engine.change))
    {
        return Result<bool>::success(false);
    }

    return json::match_string_fields(fields,
                                     {{"engine_revision", source.engine.revision},
                                      {"engine_import_sha256", source.engine.attestation_sha256},
                                      {"editor_stream_sha256", stream_hash},
                                      {"editor_inputs_sha256", source.build_inputs_sha256}},
                                     missing_string);
}

Result<bool> matches_editor_variant(const json::Fields &build, const build::Identity &identity)
{
    if (!identity.target || !identity.engine_build)
    {
        return Result<bool>::failure({ErrorCode::InvalidState, "UGS Editor build identity is incomplete"});
    }

    return json::match_string_fields(build,
                                     {{"target", *identity.target},
                                      {"engine_build", *identity.engine_build},
                                      {"engine", identity.engine},
                                      {"role", "editor"},
                                      {"configuration", "development"},
                                      {"platform", "windows"},
                                      {"architecture", "x64"}},
                                     missing_string);
}

Result<void> insert_retained_editor_file(const json::Fields &row, const fs::path &root,
                                         const fs::path &project_dir, EditorPayloadPath eligible,
                                         artifacts::FileInventory &files)
{
    auto path = required_string(row, "path");
    if (auto *error = path.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto local = platform::path_from_utf8(*path.value_if());
    if (auto *error = local.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    constexpr auto collision = "Retained UGS Editor inventory conflicts with the workspace";
    auto allowed = eligible(*local.value_if(), project_dir);
    if (auto *error = allowed.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (!*allowed.value_if())
    {
        return Result<void>::failure({ErrorCode::InvalidInput, collision});
    }

    std::error_code status;
    if (*path.value_if() != "Engine/Build/Build.version" && fs::exists(root / *local.value_if(), status))
    {
        return Result<void>::failure({ErrorCode::InvalidInput, collision});
    }

    if (status)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Cannot inspect retained UGS Editor inventory: " + status.message()});
    }

    auto bytes = receipt_number(row, "bytes");
    if (auto *error = bytes.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto digest = required_string(row, "sha256");
    if (auto *error = digest.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (!files
             .emplace(*path.value_if(),
                      artifacts::FileEvidence{*bytes.value_if(), std::string(*digest.value_if())})
             .second)
    {
        return Result<void>::failure({ErrorCode::InvalidInput, collision});
    }

    return Result<void>::success();
}

Result<artifacts::FileInventory> retained_editor_files(const json::Fields &fields, const fs::path &root,
                                                       const fs::path &project_dir,
                                                       const Checkpoint &checkpoint,
                                                       EditorPayloadPath eligible)
{
    artifacts::FileInventory files;
    auto inventory = receipt_field(fields, "files");
    if (auto *error = inventory.error_if())
    {
        return Result<artifacts::FileInventory>::failure(std::move(*error));
    }

    auto rows = json::json_objects(*inventory.value_if());
    if (auto *error = rows.error_if())
    {
        return Result<artifacts::FileInventory>::failure(std::move(*error));
    }

    for (const auto &row : *rows.value_if())
    {
        if (checkpoint)
        {
            auto ready = checkpoint();
            if (auto *error = ready.error_if())
            {
                return Result<artifacts::FileInventory>::failure(std::move(*error));
            }
        }

        auto added = insert_retained_editor_file(row, root, project_dir, eligible, files);
        if (auto *error = added.error_if())
        {
            return Result<artifacts::FileInventory>::failure(std::move(*error));
        }
    }

    auto target = platform::generic_path_to_utf8(project_dir / "Intermediate/TargetInfo.json");
    if (auto *error = target.error_if())
    {
        return Result<artifacts::FileInventory>::failure(std::move(*error));
    }

    if (!files.contains(marker_path) || !files.contains("Engine/Build/Build.version") ||
        !files.contains(*target.value_if()))
    {
        return Result<artifacts::FileInventory>::failure(
            {ErrorCode::InvalidInput, "Retained UGS archive lacks the selected project's version metadata"});
    }

    return Result<artifacts::FileInventory>::success(std::move(files));
}

Result<void> verify_editor_receipt(const json::Fields &fields, const json::Fields &archive,
                                   const json::Fields &build, const source_control::EditorSource &source,
                                   const build::Identity &identity, std::string_view name,
                                   std::string_view filename, std::uint64_t project_cl,
                                   std::uint64_t stream_cl)
{
    auto stream_hash = artifacts::sha256(source.branch);
    if (auto *error = stream_hash.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto project = matches_editor_project(fields, source, name, project_cl, stream_cl);
    if (auto *error = project.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (!*project.value_if())
    {
        return Result<void>::failure({ErrorCode::InvalidInput, conflict});
    }

    auto import = matches_editor_import(fields, source, *stream_hash.value_if());
    if (auto *error = import.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (!*import.value_if())
    {
        return Result<void>::failure({ErrorCode::InvalidInput, conflict});
    }

    auto variant = matches_editor_variant(build, identity);
    if (auto *error = variant.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (!*variant.value_if())
    {
        return Result<void>::failure({ErrorCode::InvalidInput, conflict});
    }

    auto entry = required_string(archive, "name");
    if (auto *error = entry.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*entry.value_if() != filename)
    {
        return Result<void>::failure({ErrorCode::InvalidInput, conflict});
    }

    return Result<void>::success();
}

Result<artifacts::Manifest> editor_resume_manifest(const json::Fields &fields, const json::Fields &zip,
                                                   const json::Fields &target, std::string_view filename,
                                                   const fs::path &root, const fs::path &relative,
                                                   const ResolvedBuild &editor,
                                                   const ResolvedEditorBundle &bundle,
                                                   const source_control::EditorSource &source,
                                                   const Checkpoint &checkpoint, const EditorPorts &ports)
{
    auto identity = ports.identity(editor, source.code_change);
    if (auto *error = identity.error_if())
    {
        return Result<artifacts::Manifest>::failure(std::move(*error));
    }

    auto stream_cl = receipt_number(fields, "stream_changelist");
    if (auto *error = stream_cl.error_if())
    {
        return Result<artifacts::Manifest>::failure(std::move(*error));
    }

    auto project_cl = receipt_number(fields, "source_changelist");
    if (auto *error = project_cl.error_if())
    {
        return Result<artifacts::Manifest>::failure(std::move(*error));
    }

    auto consistent = verify_editor_receipt(fields, zip, target, source, *identity.value_if(), bundle.name,
                                            filename, *project_cl.value_if(), *stream_cl.value_if());
    if (auto *error = consistent.error_if())
    {
        return Result<artifacts::Manifest>::failure(std::move(*error));
    }

    auto files = retained_editor_files(fields, root, relative.parent_path(), checkpoint, ports.eligible);
    if (auto *error = files.error_if())
    {
        return Result<artifacts::Manifest>::failure(std::move(*error));
    }

    auto origin = artifacts::editor_origin(relative, std::move(*identity.value_if()), source,
                                           std::to_string(*project_cl.value_if()),
                                           static_cast<std::int64_t>(*project_cl.value_if()), {},
                                           static_cast<std::int64_t>(*stream_cl.value_if()));
    if (auto *error = origin.error_if())
    {
        return Result<artifacts::Manifest>::failure(std::move(*error));
    }

    artifacts::Manifest manifest{artifacts::EditorBundle{},
                                 std::move(*origin.value_if()),
                                 std::move(*files.value_if()),
                                 {},
                                 bundle.name};
    return Result<artifacts::Manifest>::success(std::move(manifest));
}

struct VerifiedEditorResume
{
    artifacts::Manifest manifest;
    artifacts::ZipExport archive;
};

Result<VerifiedEditorResume> verify_editor_resume(const json::Fields &fields, const fs::path &root,
                                                  const fs::path &project, const ResolvedBuild &editor,
                                                  const ResolvedEditorBundle &bundle, const fs::path &receipt,
                                                  const source_control::EditorSource &source,
                                                  const Checkpoint &checkpoint, const EditorPorts &ports)
{
    std::error_code status;
    auto build = receipt_object(fields, "identity");
    if (auto *error = build.error_if())
    {
        return Result<VerifiedEditorResume>::failure(std::move(*error));
    }

    auto zip = receipt_object(fields, "archive");
    if (auto *error = zip.error_if())
    {
        return Result<VerifiedEditorResume>::failure(std::move(*error));
    }

    auto filename = artifacts::zip_filename(bundle.name);
    if (auto *error = filename.error_if())
    {
        return Result<VerifiedEditorResume>::failure(std::move(*error));
    }

    const auto relative = fs::canonical(project, status).lexically_relative(root);
    if (status)
    {
        return Result<VerifiedEditorResume>::failure(
            {ErrorCode::IoFailure, "Cannot resolve UGS project: " + status.message()});
    }

    auto manifest = editor_resume_manifest(fields, *zip.value_if(), *build.value_if(), *filename.value_if(),
                                           root, relative, editor, bundle, source, checkpoint, ports);
    if (auto *error = manifest.error_if())
    {
        return Result<VerifiedEditorResume>::failure(std::move(*error));
    }

    auto decoded = platform::path_from_utf8(*filename.value_if());
    if (auto *error = decoded.error_if())
    {
        return Result<VerifiedEditorResume>::failure(std::move(*error));
    }

    auto bytes = receipt_number(*zip.value_if(), "bytes");
    if (auto *error = bytes.error_if())
    {
        return Result<VerifiedEditorResume>::failure(std::move(*error));
    }

    auto digest = required_string(*zip.value_if(), "sha256");
    if (auto *error = digest.error_if())
    {
        return Result<VerifiedEditorResume>::failure(std::move(*error));
    }

    auto verified = artifacts::verify_zip_export(
        receipt.parent_path() / artifacts::zip_export_directory / *decoded.value_if(), *manifest.value_if(),
        {*bytes.value_if(), std::string(*digest.value_if())}, checkpoint);
    if (auto *error = verified.error_if())
    {
        return Result<VerifiedEditorResume>::failure(std::move(*error));
    }

    return Result<VerifiedEditorResume>::success(
        VerifiedEditorResume{std::move(*manifest.value_if()), std::move(*verified.value_if())});
}

Result<Archive> accept_editor_resume(const json::Fields &fields, VerifiedEditorResume &verified,
                                     const source_control::EditorSource &source, const fs::path &root,
                                     const fs::path &project, const fs::path &output, std::string_view text,
                                     source_control::InspectBoundEditor inspect)
{
    const auto &archive = verified.archive;
    std::error_code status;
    auto content = required_string(fields, "content_sha256");
    if (auto *error = content.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    constexpr auto changed = "UGS Editor archive provenance changed during resume";
    if (archive.content.sha256 != *content.value_if())
    {
        return Result<Archive>::failure({ErrorCode::InvalidInput, changed});
    }

    auto current = inspect(project, root);
    if (auto *error = current.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    if (*current.value_if() != source)
    {
        return Result<Archive>::failure({ErrorCode::InvalidInput, changed});
    }

    if (!fs::create_directory(output, status))
    {
        return Result<Archive>::failure(
            {ErrorCode::IoFailure, "UGS resume requires a fresh run step directory"});
    }

    auto retained = write_text(output / "editor-bundle.json", text);
    if (auto *error = retained.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    auto reused = write_text(output / "archive-reuse.json",
                             "{\"sha256\":" + artifacts::json_string(archive.archive.sha256) + "}\n");
    if (auto *error = reused.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    auto version = artifacts::editor_archive_version(verified.manifest, archive);
    if (auto *error = version.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    return Result<Archive>::success(Archive{std::move(verified.archive), std::move(*version.value_if())});
}

} // namespace

Result<Archive> resume_editor(const fs::path &source_root, const fs::path &project,
                              const ResolvedBuild &editor, const ResolvedEditorBundle &bundle,
                              const fs::path &output, const fs::path &receipt, std::string_view receipt_pin,
                              const Checkpoint &checkpoint, const EditorPorts &ports)
{
    std::error_code status;
    const auto root = fs::canonical(source_root, status);
    if (status)
    {
        return Result<Archive>::failure(
            {ErrorCode::IoFailure, "Cannot resolve UGS source: " + status.message()});
    }

    const auto *source = bundle.full_source();
    constexpr auto requirement = "UGS resume requires the verified planned Editor source";
    if (!source || !editor.target || !bundle.game_target ||
        editor.editor_code_changelist != source->code_change || !ports.inspect || !ports.identity ||
        !ports.eligible)
    {
        return Result<Archive>::failure({ErrorCode::Unavailable, requirement});
    }

    auto initial = ports.inspect(project, root);
    if (auto *error = initial.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    if (*initial.value_if() != *source)
    {
        return Result<Archive>::failure({ErrorCode::Unavailable, requirement});
    }

    auto text = pinned_receipt(root, output, receipt, receipt_pin);
    if (auto *error = text.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    auto parsed = json::json_fields(*text.value_if());
    if (auto *error = parsed.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    const auto &fields = *parsed.value_if();
    auto verified =
        verify_editor_resume(fields, root, project, editor, bundle, receipt, *source, checkpoint, ports);
    if (auto *error = verified.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    return accept_editor_resume(fields, *verified.value_if(), *source, root, project, output,
                                *text.value_if(), ports.inspect);
}

Result<EditorExport> export_editor(const fs::path &root, const fs::path &project,
                                   const ResolvedEditorBundle &bundle, const fs::path &output,
                                   const artifacts::VerifiedProduct &verified, bool prepare_publication,
                                   const Checkpoint &checkpoint, source_control::InspectBoundEditor inspect)
{
    const auto *source = bundle.full_source();
    constexpr auto changed = "UGS source changed after the editor build";
    if (!source || !inspect)
    {
        return Result<EditorExport>::failure({ErrorCode::Unavailable, changed});
    }

    auto current = inspect(project, root);
    if (auto *error = current.error_if())
    {
        return Result<EditorExport>::failure(std::move(*error));
    }

    if (*current.value_if() != *source)
    {
        return Result<EditorExport>::failure({ErrorCode::Unavailable, changed});
    }

    auto archive = artifacts::export_zip(verified, output / artifacts::zip_export_directory, checkpoint);
    if (auto *error = archive.error_if())
    {
        return Result<EditorExport>::failure(std::move(*error));
    }

    auto receipt = artifacts::editor_bundle_receipt(verified, *archive.value_if());
    if (auto *error = receipt.error_if())
    {
        return Result<EditorExport>::failure(std::move(*error));
    }

    auto written = write_text(output / "editor-bundle.json", *receipt.value_if());
    if (auto *error = written.error_if())
    {
        return Result<EditorExport>::failure(std::move(*error));
    }

    std::optional<artifacts::ArchiveVersion> version;
    if (prepare_publication)
    {
        auto prepared = artifacts::editor_archive_version({verified, *archive.value_if()}, checkpoint);
        if (auto *error = prepared.error_if())
        {
            return Result<EditorExport>::failure(std::move(*error));
        }

        version = std::move(*prepared.value_if());
    }

    return Result<EditorExport>::success(EditorExport{std::move(*archive.value_if()), std::move(version)});
}
} // namespace dh::ugs
