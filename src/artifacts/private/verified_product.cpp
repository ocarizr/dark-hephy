#include <artifacts/verified_product.hpp>

namespace fs = std::filesystem;

namespace dh::artifacts
{
Result<std::string_view> product_name(const ProductDescriptor &product)
{
    if (const auto *game = std::get_if<GamePackage>(&product))
    {
        switch (game->role)
        {
        case build::BuildRole::Game:
        case build::BuildRole::Client:
        case build::BuildRole::Server:
            return Result<std::string_view>::success("game-package");
        default:
            return Result<std::string_view>::failure({ErrorCode::InvalidInput, "Invalid game package role"});
        }
    }

    if (std::holds_alternative<EditorBundle>(product))
    {
        return Result<std::string_view>::success("editor-bundle");
    }

    return Result<std::string_view>::success("tool-bundle");
}

Result<std::string_view> source_provider_name(SourceProvider provider)
{
    switch (provider)
    {
    case SourceProvider::Git:
        return Result<std::string_view>::success("git");
    case SourceProvider::Perforce:
        return Result<std::string_view>::success("perforce");
    }

    return Result<std::string_view>::failure({ErrorCode::InvalidInput, "Invalid artifact source provider"});
}

VerifiedProduct::VerifiedProduct(Manifest manifest, fs::path stage, bool legacy_schema1,
                                 fs::path content_report)
    : evidence(std::move(manifest)), stage_path(std::move(stage)), content_report(std::move(content_report)),
      legacy_schema1(legacy_schema1)
{
}

const Manifest &VerifiedProduct::manifest() const
{
    return evidence;
}

const fs::path &VerifiedProduct::stage() const
{
    return stage_path;
}

Result<void> VerifiedProduct::verify_content_report(const std::function<Result<void>()> &checkpoint) const
{
    if (!evidence.strict_game || !evidence.strict_game->content_policy)
    {
        return Result<void>::success();
    }

    if (content_report.empty())
    {
        return Result<void>::failure(
            {ErrorCode::DependencyFailure, "Content report does not match the verified package evidence"});
    }

    auto measured = measure(content_report, checkpoint);
    if (auto *error = measured.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (measured.value_if()->sha256 != evidence.strict_game->content_policy->report_sha256)
    {
        return Result<void>::failure(
            {ErrorCode::DependencyFailure, "Content report does not match the verified package evidence"});
    }

    return Result<void>::success();
}

bool VerifiedProduct::allows_legacy_directory_replay() const
{
    return legacy_schema1 && !evidence.strict_game->content_policy;
}
} // namespace dh::artifacts
