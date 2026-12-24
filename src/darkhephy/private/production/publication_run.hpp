#pragma once

#include <application/command_ports.hpp>
#include <application/publication_policy.hpp>
#include <platform_contracts/paths.hpp>

namespace dh::production
{
using PublicationPaths = std::map<std::string, fs::path, std::less<>>;
using PublicationExports = std::map<size_t, artifacts::ZipExport>;

inline Result<fs::path> publication_directory(const fs::path &definition, const std::string &store,
                                              std::string_view store_path, const Destinations &destinations,
                                              PublicationPaths &resolved_publication_paths,
                                              const std::function<Result<void>(const fs::path &)> &validate)
{
    const auto deferred = destinations.deferred_directory_roots.find(store);
    if (deferred == destinations.deferred_directory_roots.end())
    {
        const auto found = destinations.directories.find(store);
        if (found == destinations.directories.end())
        {
            return Result<fs::path>::failure(
                {ErrorCode::InvalidState, "Missing planned artifact store: " + store});
        }

        return Result<fs::path>::success(found->second);
    }

    const auto base = definition.parent_path();
    auto resolved = artifacts::resolve_destination(base, deferred->second, store_path);
    if (auto *error = resolved.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    const auto &destination = *resolved.value_if();
    auto reserved = overlaps_reserved_directory(destination, base);
    if (auto *error = reserved.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    if (*reserved.value_if())
    {
        return Result<fs::path>::failure(
            {ErrorCode::InvalidInput, "Artifact store overlaps the definition or reserved state: " + store});
    }

    for (const auto &[other, path] : resolved_publication_paths)
    {
        if (other == store)
        {
            continue;
        }

        auto overlap = paths_overlap(destination, path);
        if (auto *error = overlap.error_if())
        {
            return Result<fs::path>::failure(std::move(*error));
        }

        if (*overlap.value_if())
        {
            return Result<fs::path>::failure(
                {ErrorCode::InvalidInput, "Overlapping artifact stores: " + other + " and " + store});
        }
    }

    auto validated = validate(destination);
    if (auto *error = validated.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    const auto [known, inserted] = resolved_publication_paths.emplace(store, destination);
    if (!inserted && known->second != destination)
    {
        return Result<fs::path>::failure(
            {ErrorCode::InvalidState, "The resolved artifact store changed during the run: " + store});
    }

    return resolved;
}

inline Result<const artifacts::ZipExport *> prepare_publication_archive(
    const PublishEffect &effect, const artifacts::VerifiedProduct &verified, const fs::path &producer_output,
    PublicationExports &publication_exports, const std::function<Result<void>()> &stop)
{
    if (!effect.request.archive)
    {
        return Result<const artifacts::ZipExport *>::success(nullptr);
    }

    auto found = publication_exports.find(effect.package_step);
    if (found == publication_exports.end())
    {
        const auto exports = producer_output / artifacts::zip_export_directory;
        auto archive = artifacts::export_zip(verified, exports, stop);
        if (auto *error = archive.error_if())
        {
            return Result<const artifacts::ZipExport *>::failure(std::move(*error));
        }

        found = publication_exports.emplace(effect.package_step, std::move(*archive.value_if())).first;
    }

    return Result<const artifacts::ZipExport *>::success(&found->second);
}

inline Result<void> report_directory_publication(Operation operation, const PublishEffect &effect,
                                                 const artifacts::PublicationLocation &location,
                                                 const artifacts::ZipExport *archive,
                                                 PublicationExports &publication_exports,
                                                 const application::RunReports &reports)
{
    if (location.export_cleanup_pending)
    {
        if (!archive)
        {
            return Result<void>::failure({ErrorCode::InvalidState, "Missing archive for pending cleanup"});
        }

        auto cleanup = reports.path({application::RunPathKind::ArchiveCleanupPending, archive->path});
        if (auto *error = cleanup.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }
    else if (effect.request.archive && effect.request.archive->transfer == artifacts::DirectoryTransfer::Move)
    {
        publication_exports.erase(effect.package_step);
    }

    auto reference = platform::path_from_utf8(location.reference);
    if (auto *error = reference.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return reports.path(
        {application::RunPathKind::OperationOutput, reference.value_if()->make_preferred(), operation});
}

inline Result<bool> engine_result_failed(const execution::EngineResult &result, Operation operation,
                                         const application::RunReports &reports)
{
    if (result.status == engine::Status::Ready)
    {
        return Result<bool>::success(false);
    }

    if (result.status == engine::Status::Unsupported || result.status == engine::Status::Blocked)
    {
        return Result<bool>::failure({ErrorCode::InvalidInput, result.diagnostic.empty()
                                                                   ? "Unreal operation is unavailable"
                                                                   : result.diagnostic});
    }

    if ((result.expected == engine::EvidenceKind::Build || result.expected == engine::EvidenceKind::Smoke) &&
        result.status == engine::Status::EvidenceUnavailable)
    {
        return Result<bool>::failure({ErrorCode::Unavailable, result.diagnostic});
    }

    auto reported = reports.failed(operation);
    if (auto *error = reported.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    return Result<bool>::success(true);
}

inline Result<void> verify_collected_product(const execution::EngineResult &result,
                                             const std::optional<artifacts::VerifiedProduct> *verified)
{
    if (!verified)
    {
        return Result<void>::success();
    }

    const auto *package = std::get_if<engine::PackageEvidence>(&result.evidence);
    if (package && package->inventory_verified && *verified)
    {
        std::error_code status;
        if (fs::equivalent(package->archive, (**verified).stage(), status))
        {
            return Result<void>::success();
        }

        if (status)
        {
            return Result<void>::failure(
                {ErrorCode::IoFailure,
                 fs::filesystem_error("equivalent", package->archive, (**verified).stage(), status).what()});
        }
    }

    return Result<void>::failure(
        {ErrorCode::InvalidState, "Collected package evidence does not match the verified product"});
}

inline Result<application::Outcome> workflow_outcome(execution::Result result)
{
    if (result.failure)
    {
        return Result<application::Outcome>::failure(std::move(*result.failure));
    }

    if (result.status == execution::Status::Cancelled)
    {
        return Result<application::Outcome>::failure({ErrorCode::Cancelled, "Run cancelled"});
    }

    switch (result.exit_code)
    {
    case 0:
        return Result<application::Outcome>::success(application::Outcome::Complete);
    case 3:
        return Result<application::Outcome>::success(application::Outcome::Blocked);
    case 4:
        return Result<application::Outcome>::success(application::Outcome::RestartRequired);
    default:
        return Result<application::Outcome>::success(application::Outcome::Failed);
    }
}
} // namespace dh::production
