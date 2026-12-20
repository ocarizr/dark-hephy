#pragma once

#include "src/application.hpp"
#include "src/cli_publication.hpp"
#include <iostream>

namespace dh::cli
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
    const auto destination = artifacts::resolve_destination(base, deferred->second, store_path);
    if (artifacts::contains_physical_path(destination, base) ||
        artifacts::contains_physical_path(base / ".git", destination) ||
        artifacts::contains_physical_path(base / state_directory, destination))
    {
        throw std::invalid_argument("Artifact store overlaps the definition or reserved state: " + store);
    }

    for (const auto &[other, path] : resolved_publication_paths)
    {
        if (other != store && (artifacts::contains_physical_path(destination, path) ||
                               artifacts::contains_physical_path(path, destination)))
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
                                                               const std::function<void()> &stop)
{
    const artifacts::ZipExport *archive = nullptr;
    if (effect.request.archive)
    {
        auto found = publication_exports.find(effect.package_step);
        if (found == publication_exports.end())
        {
            const auto exports = producer_output / artifacts::zip_export_directory;
            found = publication_exports
                        .emplace(effect.package_step, artifacts::export_zip(verified, exports, stop))
                        .first;
        }

        archive = &found->second;
    }

    return archive;
}

inline void print_publication_location(Operation operation, std::string_view reference)
{
    std::cout << dh::operation_name(operation) << " -> " << from_utf8(reference).make_preferred()
              << std::endl;
}

inline void report_directory_publication(Operation operation, const PublishEffect &effect,
                                         const artifacts::PublicationLocation &location,
                                         const artifacts::ZipExport *archive,
                                         PublicationExports &publication_exports)
{
    if (location.export_cleanup_pending)
    {
        std::cerr << "Archive committed; disposable ZIP cleanup is pending: " << archive->path << '\n';
    }
    else if (effect.request.archive && effect.request.archive->transfer == artifacts::DirectoryTransfer::Move)
    {
        publication_exports.erase(effect.package_step);
    }

    print_publication_location(operation, location.reference);
}

inline void print_archive_export(size_t index, const artifacts::ZipExport &archive)
{
    std::cout << "{\"action\":\"export_zip\",\"package_step\":" << index
              << ",\"path\":" << artifacts::json_string(path_utf8(archive.path))
              << ",\"bytes\":" << archive.archive.bytes
              << ",\"sha256\":" << artifacts::json_string(archive.archive.sha256)
              << ",\"content_sha256\":" << artifacts::json_string(archive.content.sha256);
    if (archive.content_policy)
    {
        std::cout << ",\"content_policy\":" << artifacts::content_qualification_json(*archive.content_policy);
    }

    std::cout << "}\n";
}

inline bool engine_result_failed(const execution::EngineResult &result, std::string_view name)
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

    if (result.expected == engine::EvidenceKind::Build &&
        result.status == engine::Status::EvidenceUnavailable)
    {
        throw std::runtime_error(result.diagnostic);
    }

    std::cerr << name << " failed\n";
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

inline int workflow_exit_code(const execution::Result &result)
{
    if (result.failure)
    {
        std::rethrow_exception(result.failure);
    }

    if (result.status == execution::Status::Cancelled)
    {
        throw std::runtime_error("Run cancelled");
    }

    return result.exit_code;
}
} // namespace dh::cli
