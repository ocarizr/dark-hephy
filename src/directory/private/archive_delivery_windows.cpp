#include "store_windows.hpp"
#include <artifacts/contracts/file_readback.hpp>
#include <artifacts/contracts/publication_receipts.hpp>
#include <directory/provider.hpp>
#include <limits>
#include <models/json.hpp>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/windows_files.hpp>

namespace fs = std::filesystem;

namespace dh::artifacts
{
using namespace platform::windows_files;
using platform::generic_path_to_utf8;
using platform::inspect_path;
using platform::PathKind;
using namespace directory_detail;

namespace
{
Result<std::optional<std::string>> verify_archive_drop(const fs::path &directory,
                                                       const fs::path &archive_name,
                                                       const FileEvidence &expected,
                                                       const ArchiveDropReceipt &evidence,
                                                       const std::function<Result<void>()> &checkpoint)
{
    const auto receipt = directory / receipt_filename;
    const auto manifest_path = directory / archive_manifest_filename;
    const auto zip = directory / archive_name;
    const ArchiveReplayReadback readback{
        [&](size_t limit) { return read_document(receipt, limit); },
        [&](const auto &visit) { return visit_directory(directory, visit); },
        [&](size_t limit) { return read_document(manifest_path, limit); },
        [&] { return measure(zip, checkpoint); },
    };
    return verify_archive_replay(evidence, expected, readback, archive_name, directory);
}

Result<std::optional<File>> hold_archive_source(const ZipExport &archive, bool replay, bool moving)
{
    if (replay && moving)
    {
        auto kind = inspect_path(archive.path);
        if (auto *error = kind.error_if())
        {
            return Result<std::optional<File>>::failure(std::move(*error));
        }

        if (*kind.value_if() == PathKind::Missing)
        {
            return Result<std::optional<File>>::success(std::nullopt);
        }
    }

    // Hold a single source handle across verification and optional cleanup.
    auto source =
        File::open(archive.path, GENERIC_READ | (moving ? DELETE : DWORD{0}), FILE_SHARE_READ, OPEN_EXISTING);
    if (auto *error = source.error_if())
    {
        return Result<std::optional<File>>::failure(std::move(*error));
    }

    auto identity = file_identity(*source.value_if(), archive.path);
    if (auto *error = identity.error_if())
    {
        return Result<std::optional<File>>::failure(std::move(*error));
    }

    if (!archive.matches_file_identity(*identity.value_if()))
    {
        return Result<std::optional<File>>::failure(path_error(
            ErrorCode::DependencyFailure, "The original disposable ZIP was replaced", archive.path));
    }

    return Result<std::optional<File>>::success(std::move(*source.value_if()));
}

Result<void> stage_archive(const fs::path &work, const fs::path &final, const File &source,
                           const ZipExport &archive, const fs::path &filename,
                           const ArchiveDropReceipt &receipt, bool latest, std::string_view predecessor,
                           const std::function<Result<void>()> &checkpoint)
{
    auto probed = probe_rename(work);
    if (auto *error = probed.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (latest)
    {
        auto replace = probe_replace(work);
        if (auto *error = replace.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    const auto drop = work / "drop";
    auto created = create_store_directory(drop);
    if (auto *error = created.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto transferred = stream_open_file(source, archive.path, drop / filename, checkpoint);
    if (auto *error = transferred.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*transferred.value_if() != archive.archive)
    {
        return Result<void>::failure(
            {ErrorCode::DependencyFailure, "Verified ZIP changed before publication"});
    }

    auto manifest = write_document(drop / archive_manifest_filename, receipt.manifest);
    if (auto *error = manifest.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto recorded = write_document(drop / receipt_filename, receipt.serialize(predecessor));
    if (auto *error = recorded.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto verified = verify_archive_drop(drop, filename, archive.archive, receipt, checkpoint);
    if (auto *error = verified.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (checkpoint)
    {
        auto ready = checkpoint();
        if (auto *error = ready.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    return commit_directory(drop, final);
}

Result<void> validate_archive(const ZipExport *archive, const Manifest &manifest)
{
    auto content = content_identity(manifest);
    if (auto *error = content.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (!archive || archive->content != *content.value_if() ||
        archive->content_policy != manifest.strict_game->content_policy)
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, "Archive publication requires the verified ZIP for the package"});
    }

    return Result<void>::success();
}

Result<fs::path> publication_filename(const ZipExport &archive, const fs::path &root,
                                      const fs::path &stage_path, std::string_view name)
{
    auto filename = platform::path_from_utf8(name);
    if (!filename)
    {
        return filename;
    }

    if (archive.path.filename() != *filename.value_if())
    {
        return Result<fs::path>::failure(
            {ErrorCode::InvalidInput, "Verified ZIP name does not match the planned archive publication"});
    }

    auto stage = platform::absolute_publication_path(stage_path);
    if (auto *error = stage.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    const auto exports = archive.path.parent_path();
    for (const auto &source : {*stage.value_if(), exports})
    {
        auto inside = contains_physical_path(root, source);
        auto contains = contains_physical_path(source, root);
        for (auto *relation : {&inside, &contains})
        {
            if (auto *error = relation->error_if())
            {
                return Result<fs::path>::failure(std::move(*error));
            }

            if (*relation->value_if())
            {
                return Result<fs::path>::failure(
                    {ErrorCode::InvalidInput,
                     "Artifact destination overlaps the verified stage or ZIP exports"});
            }
        }
    }

    return filename;
}

Result<std::string> latest_digest(const fs::path &root)
{
    auto latest = read_latest(root);
    if (auto *error = latest.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    return sha256(*latest.value_if());
}

Result<void> claim_archive_staging(const fs::path &path, bool &claimed)
{
    auto created = create_store_directory(path, "Could not claim private archive staging");
    if (created)
    {
        claimed = true;
    }

    return created;
}

Result<void> promote_latest(bool latest, const std::optional<std::string> &predecessor, const fs::path &work,
                            bool &claimed, const fs::path &root, const std::string &key,
                            const std::function<Result<void>()> &checkpoint)
{
    if (latest && predecessor)
    {
        auto current = latest_digest(root);
        if (auto *error = current.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (*predecessor == *current.value_if())
        {
            if (!claimed)
            {
                auto created = claim_archive_staging(work, claimed);
                if (auto *error = created.error_if())
                {
                    return Result<void>::failure(std::move(*error));
                }

                auto probed = probe_replace(work);
                if (auto *error = probed.error_if())
                {
                    return Result<void>::failure(std::move(*error));
                }
            }

            if (checkpoint)
            {
                auto ready = checkpoint();
                if (auto *error = ready.error_if())
                {
                    return Result<void>::failure(std::move(*error));
                }
            }

            return advance_latest(work, root, key);
        }
    }

    return checkpoint ? checkpoint() : Result<void>::success();
}

struct ArchiveStore
{
    fs::path builds;
    fs::path staging;
    DirectoryPins pins;
    File lock;
};

Result<ArchiveStore> prepare_archive_store(const fs::path &root,
                                           const std::function<Result<void>()> &checkpoint)
{
    auto checked = check_artifact_directories(root, false);
    if (auto *error = checked.error_if())
    {
        return Result<ArchiveStore>::failure(std::move(*error));
    }

    auto pins = DirectoryPins::open(root, validate_path_component);
    if (auto *error = pins.error_if())
    {
        return Result<ArchiveStore>::failure(std::move(*error));
    }

    auto lock = lock_store(root / lock_filename, checkpoint);
    if (auto *error = lock.error_if())
    {
        return Result<ArchiveStore>::failure(std::move(*error));
    }

    const auto builds = root / builds_directory;
    const auto staging = root / private_directory;
    auto builds_ready = prepare_store_directory(builds, *pins.value_if());
    if (auto *error = builds_ready.error_if())
    {
        return Result<ArchiveStore>::failure(std::move(*error));
    }

    auto staging_ready = prepare_store_directory(staging, *pins.value_if());
    if (auto *error = staging_ready.error_if())
    {
        return Result<ArchiveStore>::failure(std::move(*error));
    }

    auto recovered = recover_staging(staging);
    if (auto *error = recovered.error_if())
    {
        return Result<ArchiveStore>::failure(std::move(*error));
    }

    return Result<ArchiveStore>::success(
        ArchiveStore{builds, staging, std::move(*pins.value_if()), std::move(*lock.value_if())});
}

Result<void> stage_or_verify_archive(bool replay, const std::optional<File> &source, const fs::path &root,
                                     const fs::path &work, const fs::path &final, const ZipExport &archive,
                                     const fs::path &filename, const ArchiveDropReceipt &receipt,
                                     const ArchivePublication &options, bool &claimed,
                                     const std::function<Result<void>()> &checkpoint)
{
    if (!replay)
    {
        std::string predecessor = "null";
        if (options.latest)
        {
            auto latest = latest_digest(root);
            if (auto *error = latest.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            predecessor = dh::json_string(*latest.value_if());
        }

        auto created = claim_archive_staging(work, claimed);
        if (auto *error = created.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto staged = stage_archive(work, final, *source, archive, filename, receipt, options.latest,
                                    predecessor, checkpoint);
        if (auto *error = staged.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }
    else if (source)
    {
        auto bytes = stream_open_file(*source, archive.path, {}, checkpoint);
        if (auto *error = bytes.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (*bytes.value_if() != archive.archive)
        {
            return Result<void>::failure(
                {ErrorCode::DependencyFailure, "Verified ZIP changed before replay"});
        }
    }

    return Result<void>::success();
}

Result<PublicationLocation> deliver_archive(const fs::path &root, ArchiveStore &store,
                                            const ArchiveDropReceipt &receipt, const ZipExport &archive,
                                            const fs::path &filename, const ArchivePublication &options,
                                            const std::function<Result<void>()> &checkpoint)
{
    const auto final = store.builds / receipt.key;
    auto kind = inspect_path(final);
    if (auto *error = kind.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    const bool moving = options.transfer == DirectoryTransfer::Move;
    const bool replay = *kind.value_if() != PathKind::Missing;
    auto opened = hold_archive_source(archive, replay, moving);
    if (auto *error = opened.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    const auto &source = *opened.value_if();
    const auto work = store.staging / receipt.key;
    bool claimed = false;
    auto deliver = [&]() -> Result<PublicationLocation> {
        auto staged = stage_or_verify_archive(replay, source, root, work, final, archive, filename, receipt,
                                              options, claimed, checkpoint);
        if (auto *error = staged.error_if())
        {
            return Result<PublicationLocation>::failure(std::move(*error));
        }

        auto pinned = store.pins.pin(final);
        if (auto *error = pinned.error_if())
        {
            return Result<PublicationLocation>::failure(std::move(*error));
        }

        auto predecessor = verify_archive_drop(final, filename, archive.archive, receipt, checkpoint);
        if (auto *error = predecessor.error_if())
        {
            return Result<PublicationLocation>::failure(std::move(*error));
        }

        auto location = locate_receipt(receipt.key, final);
        if (auto *error = location.error_if())
        {
            return Result<PublicationLocation>::failure(std::move(*error));
        }

        auto promoted = promote_latest(options.latest, *predecessor.value_if(), work, claimed, root,
                                       receipt.key, checkpoint);
        if (auto *error = promoted.error_if())
        {
            return Result<PublicationLocation>::failure(std::move(*error));
        }

        // The archive and any requested pointer update are committed. Report cleanup
        // failure separately so callers can reconcile it without reclassifying the drop.
        if (moving && source)
        {
            FILE_DISPOSITION_INFO disposition{TRUE};
            location.value_if()->export_cleanup_pending = !SetFileInformationByHandle(
                source->get(), FileDispositionInfo, &disposition, sizeof(disposition));
        }

        return location;
    };

    auto outcome = deliver();
    if (claimed)
    {
        auto cleanup = remove_orphan(work);
        if (!cleanup)
        {
            // The next lock holder reclaims the marked staging.
            if (auto *error = outcome.error_if())
            {
                error->message += "; cannot remove incomplete archive staging";
            }
        }
    }

    return outcome;
}

} // namespace

Result<PublicationLocation> DirectoryProvider::commit_archive(const PublicationRequest &request,
                                                              const VerifiedProduct &product,
                                                              const std::function<Result<void>()> &checkpoint)
{
    const auto &manifest = product.manifest();
    const auto &options = *request.archive;
    auto valid = validate_archive(archive, manifest);
    if (auto *error = valid.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    auto stem = request.logical_name ? Result<std::string>::success(*request.logical_name)
                                     : default_logical_name(manifest.product, manifest.origin);
    if (auto *error = stem.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    auto name = zip_filename(*stem.value_if());
    if (auto *error = name.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    auto resolved = platform::absolute_publication_path(destination);
    if (auto *error = resolved.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    const auto &root = *resolved.value_if();
    auto filename = publication_filename(*archive, root, product.stage(), *name.value_if());
    if (auto *error = filename.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    const auto exports = archive->path.parent_path();

    // The original stage is neither transferred nor cleaned up by this provider.
    auto export_pins = DirectoryPins::open(exports, validate_path_component, false);
    if (auto *error = export_pins.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    auto store = prepare_archive_store(root, checkpoint);
    if (auto *error = store.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    auto record = archive_drop_receipt(request, manifest, *archive, *name.value_if());
    if (auto *error = record.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    const auto &receipt = *record.value_if();
    if (receipt.manifest.size() >= std::numeric_limits<DWORD>::max() ||
        receipt.prefix.size() > latest_record_limit * 4)
    {
        return Result<PublicationLocation>::failure(
            {ErrorCode::InvalidInput, "Archive publication evidence exceeds the supported size"});
    }

    return deliver_archive(root, *store.value_if(), receipt, *archive, *filename.value_if(), options,
                           checkpoint);
}

} // namespace dh::artifacts
