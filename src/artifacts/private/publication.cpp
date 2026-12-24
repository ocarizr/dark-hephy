#include "manifest_encoding.hpp"
#include <artifacts/publication_provider.hpp>

namespace dh::artifacts
{
namespace
{
Result<void> validate_publishable_game(const Manifest &manifest)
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
            return Result<void>::failure(
                {ErrorCode::InvalidInput, "Publication requires a qualified strict game package"});
        }

        return Result<void>::success();
    }

    auto product = product_name(manifest.product);
    if (auto *error = product.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::failure({ErrorCode::InvalidInput, "No publication verifier is available for " +
                                                               std::string(*product.value_if())});
}

Result<void> validate_publication(const PublicationRequest &request, const VerifiedProduct &product)
{
    const auto &manifest = product.manifest();
    auto valid = validate_manifest(manifest);
    if (auto *error = valid.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (request.store.empty() || product.stage().empty())
    {
        return Result<void>::failure({ErrorCode::InvalidInput, "Incomplete artifact publication request"});
    }

    if (request.logical_name)
    {
        auto name = validate_logical_name(*request.logical_name);
        if (auto *error = name.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    if (manifest.logical_name && manifest.logical_name != request.logical_name)
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, "Verified product name does not match the planned publication"});
    }

    if (manifest.product != request.product || !manifest.origin.build ||
        !manifest.origin.build->matches(request.planned_build))
    {
        return Result<void>::failure({ErrorCode::DependencyFailure,
                                      "Verified product identity does not match the planned publication"});
    }

    return validate_publishable_game(manifest);
}
} // namespace

Result<Receipt> publish_verified(PublicationProvider &provider, const PublicationRequest &request,
                                 const VerifiedProduct &product,
                                 const std::function<Result<void>()> &checkpoint,
                                 const std::function<Result<void>()> &before_delivery)
{
    auto valid = validate_publication(request, product);
    if (auto *error = valid.error_if())
    {
        return Result<Receipt>::failure(std::move(*error));
    }

    const auto &manifest = product.manifest();
    auto report = product.verify_content_report(checkpoint);
    if (auto *error = report.error_if())
    {
        return Result<Receipt>::failure(std::move(*error));
    }

    if (request.archive && manifest.strict_game->content_policy)
    {
        auto stage = verify_archive_stage(product, checkpoint);
        if (auto *error = stage.error_if())
        {
            return Result<Receipt>::failure(std::move(*error));
        }
    }

    auto content = identify_content(manifest);
    if (auto *error = content.error_if())
    {
        return Result<Receipt>::failure(std::move(*error));
    }

    if (before_delivery)
    {
        auto allowed = before_delivery();
        if (auto *error = allowed.error_if())
        {
            return Result<Receipt>::failure(std::move(*error));
        }
    }

    auto location = provider.commit(request, product, checkpoint);
    if (auto *error = location.error_if())
    {
        return Result<Receipt>::failure(std::move(*error));
    }

    return Result<Receipt>::success(Receipt{std::move(*content.value_if()), std::move(*location.value_if())});
}

} // namespace dh::artifacts
