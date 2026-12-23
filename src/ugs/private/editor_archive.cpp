#include "distribution_detail.hpp"
#include <artifacts/publication_compatibility.hpp>
#include <models/path_text.hpp>
#include <platform_contracts/legacy/paths.hpp>
#include <result/throwing_boundary.hpp>

namespace dh::ugs
{
using namespace detail;

namespace
{
constexpr auto missing_string = "Missing string in UGS target or module metadata: ";
constexpr auto marker_path = "Engine/Build/PrecompiledBinaries.txt";

bool matches_editor_project(const json::Fields &fields, const source_control::EditorSource &source,
                            std::string_view name, std::uint64_t project_cl, std::uint64_t stream_cl)
{
    return receipt_number(fields, "schema") == 1 &&
           dh::legacy::metadata_or_throw(
               json::match_string_fields(fields,
                                         {{"product", "editor_bundle"},
                                          {"format", "ugs"},
                                          {"name", name},
                                          {"source_provider", "perforce"},
                                          {"source_revision", std::to_string(project_cl)}},
                                         missing_string)) &&
           project_cl > 0 && project_cl <= stream_cl && source.project.change &&
           project_cl <= static_cast<std::uint64_t>(*source.project.change) &&
           stream_cl <= static_cast<std::uint64_t>(source.stream_change) &&
           stream_cl >= static_cast<std::uint64_t>(source.code_change) &&
           receipt_number(fields, "editor_code_changelist") ==
               static_cast<std::uint64_t>(source.code_change) &&
           receipt_number(fields, "engine_build_changelist") ==
               static_cast<std::uint64_t>(source.code_change);
}

bool matches_editor_import(const json::Fields &fields, const source_control::EditorSource &source,
                           std::string_view stream_hash)
{
    return receipt_number(fields, "engine_import_changelist") ==
               static_cast<std::uint64_t>(source.engine.change) &&
           dh::legacy::metadata_or_throw(
               json::match_string_fields(fields,
                                         {{"engine_revision", source.engine.revision},
                                          {"engine_import_sha256", source.engine.attestation_sha256},
                                          {"editor_stream_sha256", stream_hash},
                                          {"editor_inputs_sha256", source.build_inputs_sha256}},
                                         missing_string));
}

bool matches_editor_variant(const json::Fields &build, std::string_view target, std::string_view engine_build,
                            std::string_view provider)
{
    return dh::legacy::metadata_or_throw(json::match_string_fields(build,
                                                                   {{"target", target},
                                                                    {"engine_build", engine_build},
                                                                    {"engine", provider},
                                                                    {"role", "editor"},
                                                                    {"configuration", "development"},
                                                                    {"platform", "windows"},
                                                                    {"architecture", "x64"}},
                                                                   missing_string));
}

static artifacts::FileInventory retained_editor_files(const json::Fields &fields, const fs::path &root,
                                                      const fs::path &project_dir,
                                                      const std::function<void()> &checkpoint,
                                                      EditorPayloadPath eligible)
{
    artifacts::FileInventory files;
    for (const auto &row : dh::legacy::metadata_or_throw(json::json_objects(fields.at("files"))))
    {
        checkpoint();
        const auto path = required_string(row, "path");
        const auto local = from_utf8(path);
        if (!eligible(local, project_dir) ||
            (path != "Engine/Build/Build.version" && fs::exists(root / local)) ||
            !files
                 .emplace(path, artifacts::FileEvidence{receipt_number(row, "bytes"),
                                                        std::string(required_string(row, "sha256"))})
                 .second)
        {
            throw std::invalid_argument("Retained UGS Editor inventory conflicts with the workspace");
        }
    }

    if (!files.contains(marker_path) || !files.contains("Engine/Build/Build.version") ||
        !files.contains(generic_path_utf8(project_dir / "Intermediate/TargetInfo.json")))
    {
        throw std::invalid_argument("Retained UGS archive lacks the selected project's version metadata");
    }

    return files;
}

} // namespace

Archive resume_editor(const fs::path &source_root, const fs::path &project, const ResolvedBuild &editor,
                      const ResolvedEditorBundle &bundle, const fs::path &output, const fs::path &receipt,
                      std::string_view receipt_pin, const std::function<void()> &checkpoint,
                      const EditorPorts &ports)
{
    const auto root = fs::canonical(source_root);
    const auto *source = bundle.full_source();
    if (!source || !editor.target || !bundle.game_target ||
        editor.editor_code_changelist != source->code_change ||
        dh::legacy::value_or_throw(ports.inspect(project, root)) != *source)
    {
        throw std::runtime_error("UGS resume requires the verified planned Editor source");
    }

    const auto text = pinned_receipt(root, output, receipt, receipt_pin);
    const auto fields = dh::legacy::metadata_or_throw(json::json_fields(text));
    const auto build = dh::legacy::metadata_or_throw(json::json_fields(fields.at("identity")));
    const auto zip = dh::legacy::metadata_or_throw(json::json_fields(fields.at("archive")));
    const auto filename = artifacts::zip_filename(bundle.name);
    const auto relative = fs::canonical(project).lexically_relative(root);
    const auto project_dir = relative.parent_path();
    const auto stream_hash = artifacts::sha256(source->branch);
    auto build_identity = ports.identity(editor, source->code_change);
    const auto stream_cl = receipt_number(fields, "stream_changelist");
    const auto project_cl = receipt_number(fields, "source_changelist");
    if (!matches_editor_project(fields, *source, bundle.name, project_cl, stream_cl) ||
        !matches_editor_import(fields, *source, stream_hash) ||
        !matches_editor_variant(build, *build_identity.target, *build_identity.engine_build,
                                build_identity.engine) ||
        required_string(zip, "name") != filename)
    {
        throw std::invalid_argument("Retained UGS Editor receipt conflicts with the verified inputs");
    }

    auto files = retained_editor_files(fields, root, project_dir, checkpoint, ports.eligible);
    const artifacts::Manifest manifest{artifacts::EditorBundle{},
                                       artifacts::editor_origin(relative, std::move(build_identity), *source,
                                                                std::to_string(project_cl),
                                                                static_cast<std::int64_t>(project_cl), {},
                                                                static_cast<std::int64_t>(stream_cl)),
                                       std::move(files),
                                       {},
                                       bundle.name};
    const auto archive = artifacts::verify_zip_export(
        receipt.parent_path() / artifacts::zip_export_directory / from_utf8(filename), manifest,
        {receipt_number(zip, "bytes"), std::string(required_string(zip, "sha256"))}, checkpoint);
    if (archive.content.sha256 != required_string(fields, "content_sha256") ||
        dh::legacy::value_or_throw(ports.inspect(project, root)) != *source)
    {
        throw std::invalid_argument("UGS Editor archive provenance changed during resume");
    }

    if (!fs::create_directory(output))
    {
        throw std::runtime_error("UGS resume requires a fresh run step directory");
    }

    write_text(output / "editor-bundle.json", text);
    write_text(output / "archive-reuse.json",
               "{\"sha256\":" + artifacts::json_string(archive.archive.sha256) + "}\n");
    return {archive, artifacts::editor_archive_version(manifest, archive)};
}

EditorExport export_editor(const fs::path &root, const fs::path &project, const ResolvedEditorBundle &bundle,
                           const fs::path &output, const artifacts::VerifiedProduct &verified,
                           bool prepare_publication, const Checkpoint &checkpoint,
                           source_control::InspectBoundEditor inspect)
{
    const auto *source = bundle.full_source();
    if (!source || !inspect || dh::legacy::value_or_throw(inspect(project, root)) != *source)
    {
        throw std::runtime_error("UGS source changed after the editor build");
    }

    auto archive = artifacts::export_zip(verified, output / artifacts::zip_export_directory, checkpoint);
    write_text(output / "editor-bundle.json", artifacts::editor_bundle_receipt(verified, archive));
    std::optional<artifacts::ArchiveVersion> version;
    if (prepare_publication)
    {
        version = artifacts::editor_archive_version({verified, archive}, checkpoint);
    }

    return {std::move(archive), std::move(version)};
}
} // namespace dh::ugs
