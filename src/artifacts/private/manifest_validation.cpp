#include "manifest_encoding.hpp"
#include <set>

namespace dh::artifacts
{
namespace
{
bool inconsistent_source(const Origin &origin)
{
    const bool bad_perforce = origin.source_provider == SourceProvider::Perforce &&
                              (!origin.source_changelist || *origin.source_changelist <= 0 ||
                               origin.source_revision != std::to_string(*origin.source_changelist));
    const bool unexpected_change =
        origin.source_changelist && origin.source_provider != SourceProvider::Perforce;
    const bool bad_code_change =
        origin.source_code_changelist && (!origin.source_changelist || *origin.source_code_changelist <= 0 ||
                                          *origin.source_code_changelist > *origin.source_changelist);
    return bad_perforce || unexpected_change || bad_code_change;
}

Result<void> validate_source(const Origin &origin)
{
    if (origin.project == std::string{} || origin.engine_revision == std::string{} ||
        origin.source_revision == std::string{})
    {
        return Result<void>::failure({ErrorCode::InvalidInput, "Artifact origin contains empty metadata"});
    }

    if (origin.source_provider)
    {
        auto provider = source_provider_name(*origin.source_provider);
        if (auto *error = provider.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    if (inconsistent_source(origin))
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, "Artifact origin contains inconsistent source provenance"});
    }

    return Result<void>::success();
}

Result<void> validate_engine_import(const Origin &origin)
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
        return Result<void>::failure(
            {ErrorCode::InvalidInput, "Artifact origin contains inconsistent source provenance"});
    }

    return Result<void>::success();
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

Result<void> validate_ugs_provenance(const ProductDescriptor &product, const Origin &origin)
{
    if (!has_ugs_channel(origin))
    {
        return Result<void>::success();
    }

    const auto fail = [] {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, "Artifact origin contains inconsistent UGS version provenance"});
    };
    if (!has_complete_ugs_channel(product, origin))
    {
        return fail();
    }

    if (!is_digest(*origin.editor_stream_sha256) || !is_digest(*origin.editor_inputs_sha256) ||
        *origin.editor_code_changelist < *origin.engine_import_changelist ||
        *origin.editor_code_changelist > *origin.stream_changelist ||
        *origin.source_changelist > *origin.stream_changelist ||
        origin.engine_build_changelist != origin.editor_code_changelist)
    {
        return fail();
    }

    return Result<void>::success();
}

Result<void> validate_build(const Manifest &manifest)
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
            return Result<void>::failure({ErrorCode::InvalidInput, "Invalid artifact build identity"});
        }

        auto configuration = build::configuration_name(identity.configuration);
        if (auto *error = configuration.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto platform = build::platform_name(identity.platform);
        if (auto *error = platform.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto architecture = build::architecture_name(identity.architecture);
        if (auto *error = architecture.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    return Result<void>::success();
}

Result<void> validate_qualification(const Manifest &manifest)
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
            return Result<void>::failure(
                {ErrorCode::InvalidInput, "Invalid strict game package qualification"});
        }
    }

    return Result<void>::success();
}
} // namespace

Result<void> validate_manifest(const Manifest &manifest)
{
    if (manifest.logical_name)
    {
        auto name = validate_logical_name(*manifest.logical_name);
        if (auto *error = name.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    auto product = product_name(manifest.product);
    if (auto *error = product.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto inventory = validate_inventory(manifest.files);
    if (auto *error = inventory.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto source = validate_source(manifest.origin);
    if (auto *error = source.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto engine = validate_engine_import(manifest.origin);
    if (auto *error = engine.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto ugs = validate_ugs_provenance(manifest.product, manifest.origin);
    if (auto *error = ugs.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto bound = validate_build(manifest);
    if (auto *error = bound.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return validate_qualification(manifest);
}
} // namespace dh::artifacts
