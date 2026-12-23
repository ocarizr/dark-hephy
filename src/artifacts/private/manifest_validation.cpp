#include "manifest_encoding.hpp"
#include <result/throwing_boundary.hpp>
#include <set>
#include <stdexcept>

namespace dh::artifacts
{
namespace
{
void validate_source(const Origin &origin)
{
    if (origin.project == std::string{} || origin.engine_revision == std::string{} ||
        origin.source_revision == std::string{})
    {
        throw std::invalid_argument("Artifact origin contains empty metadata");
    }

    if (origin.source_provider)
    {
        source_provider_name(*origin.source_provider);
    }

    const bool bad_perforce = origin.source_provider == SourceProvider::Perforce &&
                              (!origin.source_changelist || *origin.source_changelist <= 0 ||
                               origin.source_revision != std::to_string(*origin.source_changelist));
    const bool unexpected_change =
        origin.source_changelist && origin.source_provider != SourceProvider::Perforce;
    const bool bad_code_change =
        origin.source_code_changelist && (!origin.source_changelist || *origin.source_code_changelist <= 0 ||
                                          *origin.source_code_changelist > *origin.source_changelist);
    if (bad_perforce || unexpected_change || bad_code_change)
    {
        throw std::invalid_argument("Artifact origin contains inconsistent source provenance");
    }
}

void validate_engine_import(const Origin &origin)
{
    const bool bad_import = origin.engine_import_changelist &&
                            (*origin.engine_import_changelist <= 0 || !origin.engine_revision ||
                             !origin.engine_import_sha256 || !is_digest(*origin.engine_import_sha256));
    const bool bad_engine_build = origin.engine_import_changelist &&
                                  (!origin.engine_build_changelist || *origin.engine_build_changelist < 0);
    const bool unexpected_import_proof =
        (origin.engine_import_sha256 || origin.engine_build_changelist) && !origin.engine_import_changelist;
    if (bad_import || bad_engine_build || unexpected_import_proof)
    {
        throw std::invalid_argument("Artifact origin contains inconsistent source provenance");
    }
}

bool has_ugs_channel(const Origin &origin)
{
    return origin.stream_changelist || origin.editor_code_changelist || origin.editor_stream_sha256 ||
           origin.editor_inputs_sha256;
}

bool has_complete_ugs_channel(const ProductDescriptor &product, const Origin &origin)
{
    return std::holds_alternative<EditorBundle>(product) && origin.source_changelist &&
           origin.stream_changelist && origin.editor_code_changelist && origin.engine_import_changelist &&
           origin.editor_stream_sha256 && origin.editor_inputs_sha256;
}

void validate_ugs_provenance(const ProductDescriptor &product, const Origin &origin)
{
    if (!has_ugs_channel(origin))
    {
        return;
    }

    const auto fail = [] {
        throw std::invalid_argument("Artifact origin contains inconsistent UGS version provenance");
    };
    if (!has_complete_ugs_channel(product, origin))
    {
        fail();
    }

    if (!is_digest(*origin.editor_stream_sha256) || !is_digest(*origin.editor_inputs_sha256) ||
        *origin.editor_code_changelist < *origin.engine_import_changelist ||
        *origin.editor_code_changelist > *origin.stream_changelist ||
        *origin.source_changelist > *origin.stream_changelist ||
        origin.engine_build_changelist != origin.editor_code_changelist)
    {
        fail();
    }
}

void validate_build(const Manifest &manifest)
{
    const auto &origin = manifest.origin;
    if (origin.build)
    {
        const auto &identity = *origin.build;
        const auto *game = std::get_if<GamePackage>(&manifest.product);
        const auto expected_role =
            game ? game->role
                 : (std::holds_alternative<EditorBundle>(manifest.product) ? build::BuildRole::Editor
                                                                           : build::BuildRole::Program);
        if (identity.role != expected_role || identity.engine.empty() ||
            (identity.target && !build::valid_target_name(*identity.target)) ||
            identity.engine_build == std::string{})
        {
            throw std::invalid_argument("Invalid artifact build identity");
        }

        dh::legacy::value_or_throw(build::configuration_name(identity.configuration));
        dh::legacy::value_or_throw(build::platform_name(identity.platform));
        dh::legacy::value_or_throw(build::architecture_name(identity.architecture));
    }
}

void validate_qualification(const Manifest &manifest)
{
    if (manifest.strict_game)
    {
        const auto &qualification = *manifest.strict_game;
        const std::set<std::string_view, std::less<>> scenes(qualification.scenes.begin(),
                                                             qualification.scenes.end());
        if (!std::holds_alternative<GamePackage>(manifest.product) ||
            qualification.container == PackageContainer::ProjectDefault || scenes.empty() ||
            scenes.contains("") || scenes.size() != qualification.scenes.size() ||
            (qualification.boot_scene && !scenes.contains(*qualification.boot_scene)) ||
            (qualification.content_policy &&
             (!is_digest(qualification.content_policy->report_sha256) ||
              qualification.content_policy->explained_unexpected > qualification.content_policy->warnings)))
        {
            throw std::invalid_argument("Invalid strict game package qualification");
        }
    }
}
} // namespace

void validate_manifest(const Manifest &manifest)
{
    if (manifest.logical_name)
    {
        validate_logical_name(*manifest.logical_name);
    }

    product_name(manifest.product);
    validate_inventory(manifest.files);

    validate_source(manifest.origin);
    validate_engine_import(manifest.origin);
    validate_ugs_provenance(manifest.product, manifest.origin);
    validate_build(manifest);
    validate_qualification(manifest);
}
} // namespace dh::artifacts
