#include "artifact_manifest.hpp"
#include "artifact_publication_stage.hpp"
#include <darkhephy/artifacts/publication_provider.hpp>
#include <stdexcept>

namespace dh::artifacts
{
namespace
{
void validate_publishable_game(const Manifest &manifest)
{
    if (const auto *game = std::get_if<GamePackage>(&manifest.product))
    {
        const auto &identity = *manifest.origin.build;
        if (game->role != build::BuildRole::Game || identity.platform != build::TargetPlatform::Windows ||
            identity.architecture != build::Architecture::X64 ||
            (identity.configuration != build::BuildConfiguration::Development &&
             identity.configuration != build::BuildConfiguration::DebugGame &&
             identity.configuration != build::BuildConfiguration::Shipping) ||
            !identity.engine_build || !manifest.strict_game)
        {
            throw std::invalid_argument("Publication requires a qualified strict game package");
        }
    }
    else
    {
        throw std::invalid_argument("No publication verifier is available for " +
                                    std::string(product_name(manifest.product)));
    }
}
} // namespace

Receipt publish_verified(PublicationProvider &provider, const PublicationRequest &request,
                         const VerifiedProduct &product, const std::function<void()> &checkpoint,
                         const std::function<void()> &before_delivery)
{
    const auto &manifest = product.manifest();
    validate_manifest(manifest);
    if (request.store.empty() || product.stage().empty())
    {
        throw std::invalid_argument("Incomplete artifact publication request");
    }

    if (request.logical_name)
    {
        validate_logical_name(*request.logical_name);
    }

    if (manifest.logical_name && manifest.logical_name != request.logical_name)
    {
        throw std::invalid_argument("Verified product name does not match the planned publication");
    }

    if (manifest.product != request.product || !manifest.origin.build ||
        !manifest.origin.build->matches(request.planned_build))
    {
        throw std::runtime_error("Verified product identity does not match the planned publication");
    }

    validate_publishable_game(manifest);

    product.verify_content_report(checkpoint);
    if (request.archive && manifest.strict_game->content_policy)
    {
        verify_archive_stage(product, checkpoint);
    }

    auto content = identify_content(manifest);
    if (before_delivery)
    {
        before_delivery();
    }

    return {std::move(content), provider.commit(request, product, checkpoint)};
}
} // namespace dh::artifacts
