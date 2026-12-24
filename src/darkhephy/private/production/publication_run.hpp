#pragma once

#include <application/command_ports.hpp>
#include <application/publication_policy.hpp>
#include <result/throwing_boundary.hpp>

namespace dh::production
{
using PublicationPaths = std::map<std::string, fs::path, std::less<>>;
using PublicationExports = std::map<size_t, artifacts::ZipExport>;

inline fs::path publication_directory(const fs::path &definition, const std::string &store,
                                      std::string_view store_path, const Destinations &destinations,
                                      PublicationPaths &resolved_publication_paths,
                                      const std::function<void(const fs::path &)> &validate)
{
    const auto deferred = destinations.deferred_directory_roots.find(store);
    if (deferred == destinations.deferred_directory_roots.end())
    {
        return destinations.directories.at(store);
    }

    const auto base = definition.parent_path();
    const auto destination =
        dh::legacy::value_or_throw(artifacts::resolve_destination(base, deferred->second, store_path));
    if (dh::legacy::value_or_throw(artifacts::contains_physical_path(destination, base)) ||
        dh::legacy::value_or_throw(artifacts::contains_physical_path(base / ".git", destination)) ||
        dh::legacy::value_or_throw(artifacts::contains_physical_path(base / state_directory, destination)))
    {
        throw std::invalid_argument("Artifact store overlaps the definition or reserved state: " + store);
    }

    for (const auto &[other, path] : resolved_publication_paths)
    {
        if (other != store &&
            (dh::legacy::value_or_throw(artifacts::contains_physical_path(destination, path)) ||
             dh::legacy::value_or_throw(artifacts::contains_physical_path(path, destination))))
        {
            throw std::invalid_argument("Overlapping artifact stores: " + other + " and " + store);
        }
    }

    validate(destination);
    const auto [known, inserted] = resolved_publication_paths.emplace(store, destination);
    if (!inserted && known->second != destination)
    {
        throw std::runtime_error("The resolved artifact store changed during the run: " + store);
    }

    return destination;
}

inline const artifacts::ZipExport *prepare_publication_archive(const PublishEffect &effect,
                                                               const artifacts::VerifiedProduct &verified,
                                                               const fs::path &producer_output,
                                                               PublicationExports &publication_exports,
                                                               const std::function<Result<void>()> &stop)
{
    const artifacts::ZipExport *archive = nullptr;
    if (effect.request.archive)
    {
        auto found = publication_exports.find(effect.package_step);
        if (found == publication_exports.end())
        {
            const auto exports = producer_output / artifacts::zip_export_directory;
            found = publication_exports
                        .emplace(effect.package_step,
                                 dh::legacy::value_or_throw(artifacts::export_zip(verified, exports, stop)))
                        .first;
        }

        archive = &found->second;
    }

    return archive;
}

inline void report_directory_publication(Operation operation, const PublishEffect &effect,
                                         const artifacts::PublicationLocation &location,
                                         const artifacts::ZipExport *archive,
                                         PublicationExports &publication_exports,
                                         const application::RunReports &reports)
{
    if (location.export_cleanup_pending)
    {
        reports.path({application::RunPathKind::ArchiveCleanupPending, archive->path});
    }
    else if (effect.request.archive && effect.request.archive->transfer == artifacts::DirectoryTransfer::Move)
    {
        publication_exports.erase(effect.package_step);
    }

    reports.path({application::RunPathKind::OperationOutput, from_utf8(location.reference).make_preferred(),
                  operation});
}

inline bool engine_result_failed(const execution::EngineResult &result, Operation operation,
                                 const application::RunReports &reports)
{
    if (result.status == engine::Status::Ready)
    {
        return false;
    }

    if (result.status == engine::Status::Unsupported || result.status == engine::Status::Blocked)
    {
        throw std::invalid_argument(result.diagnostic.empty() ? "Unreal operation is unavailable"
                                                              : result.diagnostic);
    }

    if ((result.expected == engine::EvidenceKind::Build || result.expected == engine::EvidenceKind::Smoke) &&
        result.status == engine::Status::EvidenceUnavailable)
    {
        throw std::runtime_error(result.diagnostic);
    }

    reports.failed(operation);
    return true;
}

inline void verify_collected_product(const execution::EngineResult &result,
                                     const std::optional<artifacts::VerifiedProduct> *verified)
{
    if (!verified)
    {
        return;
    }

    const auto *package = std::get_if<engine::PackageEvidence>(&result.evidence);
    if (!package || !package->inventory_verified || !*verified ||
        !fs::equivalent(package->archive, (**verified).stage()))
    {
        throw std::logic_error("Collected package evidence does not match the verified product");
    }
}

inline application::Outcome workflow_outcome(const execution::Result &result)
{
    if (result.failure)
    {
        std::rethrow_exception(result.failure);
    }

    if (result.status == execution::Status::Cancelled)
    {
        throw std::runtime_error("Run cancelled");
    }

    switch (result.exit_code)
    {
    case 0:
        return application::Outcome::Complete;
    case 3:
        return application::Outcome::Blocked;
    case 4:
        return application::Outcome::RestartRequired;
    default:
        return application::Outcome::Failed;
    }
}
} // namespace dh::production
