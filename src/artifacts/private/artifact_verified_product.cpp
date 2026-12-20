#include "darkhephy/artifacts/verified_product.hpp"
#include <stdexcept>

namespace fs = std::filesystem;

namespace dh::artifacts
{
std::string_view product_name(const ProductDescriptor &product)
{
    if (const auto *game = std::get_if<GamePackage>(&product))
    {
        switch (game->role)
        {
        case build::BuildRole::Game:
        case build::BuildRole::Client:
        case build::BuildRole::Server:
            return "game-package";
        default:
            throw std::invalid_argument("Invalid game package role");
        }
    }

    if (std::holds_alternative<EditorBundle>(product))
    {
        return "editor-bundle";
    }

    return "tool-bundle";
}

std::string_view source_provider_name(SourceProvider provider)
{
    switch (provider)
    {
    case SourceProvider::Git:
        return "git";
    case SourceProvider::Perforce:
        return "perforce";
    }

    throw std::invalid_argument("Invalid artifact source provider");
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

void VerifiedProduct::verify_content_report(const std::function<void()> &checkpoint) const
{
    if (evidence.strict_game && evidence.strict_game->content_policy &&
        (content_report.empty() ||
         measure(content_report, checkpoint).sha256 != evidence.strict_game->content_policy->report_sha256))
    {
        throw std::runtime_error("Content report does not match the verified package evidence");
    }
}

bool VerifiedProduct::allows_legacy_directory_replay() const
{
    return legacy_schema1 && !evidence.strict_game->content_policy;
}
} // namespace dh::artifacts
