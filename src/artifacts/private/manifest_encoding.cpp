#include "manifest_encoding.hpp"
#include <models/json.hpp>

namespace dh::artifacts
{
std::string files_json(const FileInventory &files)
{
    std::string result = "[";
    std::string_view separator;
    for (const auto &[path, file] : files)
    {
        result += separator;
        result += "{\"path\":" + json_string(path) + ",\"bytes\":" + std::to_string(file.bytes) +
                  ",\"sha256\":" + json_string(file.sha256) + "}";
        separator = ",";
    }

    return result + ']';
}

Result<std::string> provenance_json(const Origin &origin)
{
    if (origin.source_provider != SourceProvider::Perforce && !origin.engine_import_changelist)
    {
        return Result<std::string>::success();
    }

    std::string result;
    if (origin.source_provider)
    {
        auto provider = source_provider_name(*origin.source_provider);
        if (auto *error = provider.error_if())
        {
            return Result<std::string>::failure(std::move(*error));
        }

        result += ",\"source_provider\":" + json_string(*provider.value_if());
    }

    if (origin.source_revision)
    {
        result += ",\"source_revision\":" + json_string(*origin.source_revision);
    }

    if (origin.source_changelist)
    {
        result += ",\"source_changelist\":" + std::to_string(*origin.source_changelist);
    }

    if (origin.stream_changelist)
    {
        result += ",\"stream_changelist\":" + std::to_string(*origin.stream_changelist);
    }

    if (origin.editor_code_changelist)
    {
        result += ",\"editor_code_changelist\":" + std::to_string(*origin.editor_code_changelist) +
                  ",\"editor_stream_sha256\":" + json_string(*origin.editor_stream_sha256) +
                  ",\"editor_inputs_sha256\":" + json_string(*origin.editor_inputs_sha256);
    }

    if (origin.source_code_changelist)
    {
        result += ",\"source_code_changelist\":" + std::to_string(*origin.source_code_changelist);
    }

    if (origin.engine_import_changelist)
    {
        result += ",\"engine_revision\":" + json_string(*origin.engine_revision) +
                  ",\"engine_build_changelist\":" + std::to_string(*origin.engine_build_changelist) +
                  ",\"engine_import_changelist\":" + std::to_string(*origin.engine_import_changelist) +
                  ",\"engine_import_sha256\":" + json_string(*origin.engine_import_sha256);
    }

    return Result<std::string>::success(std::move(result));
}

Result<std::string> directory_manifest(std::string_view store, const Manifest &manifest,
                                       DirectorySchema schema)
{
    if (!manifest.strict_game)
    {
        return Result<std::string>::failure(
            {ErrorCode::InvalidInput, "Publication requires a qualified strict game package"});
    }

    const auto strict_game_type = manifest.strict_game->container == PackageContainer::IoStore
                                      ? "unreal-selected-scene-iostore"
                                      : "unreal-selected-scene-pak";
    constexpr std::string_view legacy_game_type = "unreal-win64-development-legacy-pak";
    auto result =
        "{\"schema\":" + std::to_string(static_cast<unsigned>(schema)) + ",\"store\":" + json_string(store) +
        ",\"type\":" + json_string(schema == DirectorySchema::Legacy ? legacy_game_type : strict_game_type);
    if (schema == DirectorySchema::ResolvedBuild)
    {
        if (!manifest.origin.build)
        {
            return Result<std::string>::failure({ErrorCode::InvalidInput, "Invalid artifact build identity"});
        }

        auto identity = identity_json(*manifest.origin.build);
        if (auto *error = identity.error_if())
        {
            return Result<std::string>::failure(std::move(*error));
        }

        auto provenance = provenance_json(manifest.origin);
        if (auto *error = provenance.error_if())
        {
            return Result<std::string>::failure(std::move(*error));
        }

        result += ",\"identity\":" + *identity.value_if();
        result += *provenance.value_if();
    }

    if (const auto &policy = manifest.strict_game->content_policy)
    {
        result += ",\"content_policy\":" + content_qualification_json(*policy);
    }

    return Result<std::string>::success(result + ",\"files\":" + files_json(manifest.files) + '}');
}

Result<ContentIdentity> identify_content(const Manifest &manifest)
{
    auto name = product_name(manifest.product);
    if (auto *error = name.error_if())
    {
        return Result<ContentIdentity>::failure(std::move(*error));
    }

    constexpr unsigned schema = 1;
    auto canonical =
        "{\"schema\":" + std::to_string(schema) + ",\"product\":" + json_string(*name.value_if());
    if (const auto *game = std::get_if<GamePackage>(&manifest.product))
    {
        auto role = build::role_name(game->role);
        if (auto *error = role.error_if())
        {
            return Result<ContentIdentity>::failure(std::move(*error));
        }

        canonical += ",\"role\":" + json_string(*role.value_if());
    }

    canonical += ",\"files\":" + files_json(manifest.files) + '}';
    auto hash = hash_artifact_text(canonical, "Artifact content hashing is unavailable on this host");
    if (auto *error = hash.error_if())
    {
        return Result<ContentIdentity>::failure(std::move(*error));
    }

    return Result<ContentIdentity>::success(ContentIdentity{std::move(*hash.value_if())});
}

Result<ContentIdentity> content_identity(const Manifest &manifest)
{
    auto valid = validate_manifest(manifest);
    if (auto *error = valid.error_if())
    {
        return Result<ContentIdentity>::failure(std::move(*error));
    }

    return identify_content(manifest);
}
} // namespace dh::artifacts
