#include "store_windows.hpp"
#include <artifacts/contracts/file_readback.hpp>
#include <artifacts/contracts/publication_receipts.hpp>
#include <directory/provider.hpp>
#include <limits>
#include <models/json.hpp>
#include <platform_contracts/legacy/paths.hpp>
#include <platform_contracts/windows_files.hpp>
#include <result/throwing_boundary.hpp>

namespace fs = std::filesystem;

namespace dh::artifacts
{
using namespace platform::windows_files;
using platform::generic_path_utf8;
using platform::inspect_path;
using platform::PathKind;
using namespace directory_detail;

namespace
{
constexpr std::string_view payload_directory = "files";

std::optional<std::string> verify_archive_drop(const fs::path &directory, const fs::path &archive_name,
                                               const FileEvidence &expected,
                                               const ArchiveDropReceipt &evidence,
                                               const std::function<void()> &checkpoint)
{
    const auto receipt = directory / receipt_filename;
    const auto manifest_path = directory / archive_manifest_filename;
    const auto zip = directory / archive_name;
    const ArchiveReplayReadback readback{
        [&](size_t limit) { return dh::legacy::value_or_throw(read_document(receipt, limit)); },
        [&](const auto &visit) {
            for (const auto &entry : fs::directory_iterator(directory))
            {
                visit(entry.path());
            }
        },
        [&](size_t limit) { return dh::legacy::value_or_throw(read_document(manifest_path, limit)); },
        [&] { return measure(zip, checkpoint); },
    };
    return verify_archive_replay(evidence, expected, readback, archive_name, directory);
}

class ArchiveScratch
{
  public:
    explicit ArchiveScratch(fs::path path) : path(std::move(path))
    {
        if (!fs::create_directory(this->path))
        {
            throw std::runtime_error("Could not claim private archive staging: " +
                                     generic_path_utf8(this->path));
        }
    }

    ~ArchiveScratch()
    {
        try
        {
            remove_orphan(path);
        }
        catch (const std::exception &)
        {
            // The next lock holder reclaims the marked staging.
        }
    }

    ArchiveScratch(const ArchiveScratch &) = delete;
    ArchiveScratch &operator=(const ArchiveScratch &) = delete;

    const fs::path path;
};

void verify_receipt(const fs::path &directory, const std::string &expected, const FileInventory &inventory,
                    const std::function<void()> &checkpoint)
{
    const auto path = directory / receipt_filename;
    const auto file =
        dh::legacy::value_or_throw(File::open(path, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING));
    std::string actual(expected.size() + 1, '\0');
    DWORD count = 0;
    if (!ReadFile(file.get(), actual.data(), static_cast<DWORD>(actual.size()), &count, nullptr) ||
        count != expected.size() || std::string_view(actual).substr(0, count) != expected)
    {
        throw std::runtime_error("Conflicting committed artifact receipt: " + generic_path_utf8(directory));
    }

    const auto files = directory / payload_directory;
    for (const auto &entry : fs::directory_iterator(directory))
    {
        if (entry.path() != path && entry.path() != files)
        {
            throw std::runtime_error("Unexpected entry in committed artifact drop: " +
                                     generic_path_utf8(entry.path()));
        }
    }

    verify_artifact_tree(files, {}, inventory, checkpoint);
}

void stage_tree(const fs::path &work, const fs::path &source, const FileInventory &files,
                const std::string &receipt, const std::function<void()> &checkpoint)
{
    const auto data = work / payload_directory;
    try
    {
        probe_rename(work);
        fs::create_directory(data);
        verify_artifact_tree(fs::absolute(source), data, files, checkpoint);
        verify_artifact_tree(data, {}, files, checkpoint);
        const auto marker = work / receipt_filename;
        {
            const auto file = dh::legacy::value_or_throw(File::open(marker, GENERIC_WRITE, 0, CREATE_NEW));
            dh::legacy::value_or_throw(
                write_bytes(file, receipt.data(), static_cast<DWORD>(receipt.size()), marker));
            dh::legacy::value_or_throw(flush_file(file, marker));
        }

        if (checkpoint)
        {
            checkpoint();
        }
    }
    catch (...)
    {
        // Preserve the original failure. A future owner can recover leftover staging.
        try
        {
            remove_orphan(work);
        }
        catch (const std::exception &)
        {
        }

        throw;
    }
}

void hold_archive_source(std::optional<File> &source, const ZipExport &archive, bool replay, bool moving)
{
    if (!replay || !moving || dh::legacy::value_or_throw(inspect_path(archive.path)) != PathKind::Missing)
    {
        // Hold a single source handle across verification and optional cleanup.
        source.emplace(dh::legacy::value_or_throw(File::open(
            archive.path, GENERIC_READ | (moving ? DELETE : DWORD{0}), FILE_SHARE_READ, OPEN_EXISTING)));
        if (!archive.matches_file_identity(dh::legacy::value_or_throw(file_identity(*source, archive.path))))
        {
            throw std::runtime_error("The original disposable ZIP was replaced: " +
                                     generic_path_utf8(archive.path));
        }
    }
}

void stage_archive(const ArchiveScratch &work, const fs::path &final, const File &source,
                   const ZipExport &archive, const fs::path &filename, const ArchiveDropReceipt &receipt,
                   bool latest, std::string_view predecessor, const std::function<void()> &checkpoint)
{
    probe_rename(work.path);
    if (latest)
    {
        probe_replace(work.path);
    }

    const auto drop = work.path / "drop";
    fs::create_directory(drop);
    if (stream_open_file(source, archive.path, drop / filename, checkpoint) != archive.archive)
    {
        throw std::runtime_error("Verified ZIP changed before publication");
    }

    dh::legacy::value_or_throw(write_document(drop / archive_manifest_filename, receipt.manifest));
    dh::legacy::value_or_throw(write_document(drop / receipt_filename, receipt.serialize(predecessor)));
    verify_archive_drop(drop, filename, archive.archive, receipt, checkpoint);
    if (checkpoint)
    {
        checkpoint();
    }

    try
    {
        dh::legacy::value_or_throw(rename_exclusive(drop, final));
    }
    catch (const fs::filesystem_error &)
    {
        if (dh::legacy::value_or_throw(inspect_path(final)) != PathKind::Directory)
        {
            throw;
        }
    }
}

void validate_archive(const ZipExport *archive, const Manifest &manifest)
{
    const auto content = content_identity(manifest);
    if (!archive || archive->content != content ||
        archive->content_policy != manifest.strict_game->content_policy)
    {
        throw std::invalid_argument("Archive publication requires the verified ZIP for the package");
    }
}

fs::path publication_filename(const ZipExport &archive, const fs::path &root, const fs::path &stage_path,
                              std::string_view name)
{
    const auto filename = from_utf8(name);
    if (archive.path.filename() != filename)
    {
        throw std::invalid_argument("Verified ZIP name does not match the planned archive publication");
    }

    const auto stage = fs::absolute(stage_path).make_preferred();
    const auto exports = archive.path.parent_path();
    for (const auto &source : {stage, exports})
    {
        if (contains_physical_path(root, source) || contains_physical_path(source, root))
        {
            throw std::invalid_argument("Artifact destination overlaps the verified stage or ZIP exports");
        }
    }

    return filename;
}

void promote_latest(bool latest, const std::optional<std::string> &predecessor,
                    std::optional<ArchiveScratch> &work, const fs::path &staging, const fs::path &root,
                    const std::string &key, const std::function<void()> &checkpoint)
{
    if (latest && predecessor && *predecessor == sha256(read_latest(root)))
    {
        if (!work)
        {
            work.emplace(staging / key);
            probe_replace(work->path);
        }

        if (checkpoint)
        {
            checkpoint();
        }

        advance_latest(work->path, root, key);
    }
    else if (checkpoint)
    {
        checkpoint();
    }
}

} // namespace

PublicationLocation DirectoryProvider::commit(const PublicationRequest &request,
                                              const VerifiedProduct &product,
                                              const std::function<void()> &checkpoint)
{
    if (request.archive)
    {
        return commit_archive(request, product, checkpoint);
    }

    const auto &manifest = product.manifest();
    const auto &files = manifest.files;
    const auto [key, receipt] = raw_drop_receipt(request.store, manifest, false);
    const auto root = fs::absolute(destination);
    check_artifact_directories(root, false);
    auto pins = dh::legacy::value_or_throw(DirectoryPins::open(root, validate_path_component));
    const auto lock = dh::legacy::value_or_throw(lock_store(root / lock_filename, checkpoint));
    const auto staging = root / private_directory;
    check_artifact_directories(staging, false);
    fs::create_directory(staging);
    dh::legacy::value_or_throw(pins.pin(staging));
    const auto work = staging / key;
    const auto final = root / key;
    const auto location = [](const std::string &key, const fs::path &directory) {
        return PublicationLocation{key, generic_path_utf8(directory / receipt_filename)};
    };
    const auto replay = [&](const std::string &committed_key,
                            const std::string &expected_receipt) -> std::optional<PublicationLocation> {
        const auto directory = root / committed_key;
        const auto kind = dh::legacy::value_or_throw(inspect_path(directory));
        if (kind == PathKind::Missing)
        {
            return std::nullopt;
        }

        if (kind != PathKind::Directory)
        {
            throw std::runtime_error("Conflicting artifact commit path: " + generic_path_utf8(directory));
        }

        dh::legacy::value_or_throw(pins.pin(directory));
        verify_receipt(directory, expected_receipt, files, checkpoint);
        verify_artifact_tree(fs::absolute(product.stage()), {}, files, checkpoint);
        recover_staging(staging);
        return location(committed_key, directory);
    };
    if (auto committed = replay(key, receipt))
    {
        return std::move(*committed);
    }

    if (product.allows_legacy_directory_replay())
    {
        const auto legacy = raw_drop_receipt(request.store, manifest, true);
        if (auto committed = replay(legacy.key, legacy.text))
        {
            return std::move(*committed);
        }
    }

    recover_staging(staging);
    if (!fs::create_directory(work))
    {
        throw std::runtime_error("Could not claim private artifact staging: " + generic_path_utf8(work));
    }

    stage_tree(work, product.stage(), files, receipt, checkpoint);

    // A failed rename may have committed remotely. Leave staging alone and reconcile on retry.
    try
    {
        dh::legacy::value_or_throw(rename_exclusive(work, final));
    }
    catch (const fs::filesystem_error &)
    {
        if (dh::legacy::value_or_throw(inspect_path(final)) != PathKind::Directory)
        {
            throw;
        }
    }

    dh::legacy::value_or_throw(pins.pin(final));
    verify_receipt(final, receipt, files, {});
    return location(key, final);
}

PublicationLocation DirectoryProvider::commit_archive(const PublicationRequest &request,
                                                      const VerifiedProduct &product,
                                                      const std::function<void()> &checkpoint)
{
    const auto &manifest = product.manifest();
    const auto &options = request.archive.value();
    const bool moving = options.transfer == DirectoryTransfer::Move;
    validate_archive(archive, manifest);
    const auto name =
        zip_filename(request.logical_name ? *request.logical_name
                                          : default_logical_name(manifest.product, manifest.origin));
    const auto root = fs::absolute(destination).make_preferred();
    const auto filename = publication_filename(*archive, root, product.stage(), name);
    const auto exports = archive->path.parent_path();

    // The original stage is neither transferred nor cleaned up by this provider.
    const auto export_pins =
        dh::legacy::value_or_throw(DirectoryPins::open(exports, validate_path_component, false));
    check_artifact_directories(root, false);
    auto pins = dh::legacy::value_or_throw(DirectoryPins::open(root, validate_path_component));
    const auto lock = dh::legacy::value_or_throw(lock_store(root / lock_filename, checkpoint));
    const auto builds = root / builds_directory;
    const auto staging = root / private_directory;
    check_artifact_directories(builds, false);
    check_artifact_directories(staging, false);
    fs::create_directory(builds);
    fs::create_directory(staging);
    dh::legacy::value_or_throw(pins.pin(builds));
    dh::legacy::value_or_throw(pins.pin(staging));
    recover_staging(staging);

    const auto receipt = archive_drop_receipt(request, manifest, *archive, name);
    const auto &[key, manifest_text, receipt_prefix] = receipt;
    if (manifest_text.size() >= std::numeric_limits<DWORD>::max() ||
        receipt_prefix.size() > latest_record_limit * 4)
    {
        throw std::invalid_argument("Archive publication evidence exceeds the supported size");
    }

    const auto final = builds / key;
    const bool replay = dh::legacy::value_or_throw(inspect_path(final)) != PathKind::Missing;
    std::optional<File> source;
    hold_archive_source(source, *archive, replay, moving);

    const auto verify = [&](const fs::path &directory) {
        return verify_archive_drop(directory, filename, archive->archive, receipt, checkpoint);
    };
    std::optional<ArchiveScratch> work;
    if (!replay)
    {
        const auto predecessor = options.latest ? dh::json_string(sha256(read_latest(root))) : "null";
        work.emplace(staging / key);
        stage_archive(*work, final, *source, *archive, filename, receipt, options.latest, predecessor,
                      checkpoint);
    }
    else if (source && stream_open_file(*source, archive->path, {}, checkpoint) != archive->archive)
    {
        throw std::runtime_error("Verified ZIP changed before replay");
    }

    dh::legacy::value_or_throw(pins.pin(final));
    const auto predecessor = verify(final);
    PublicationLocation location{key, generic_path_utf8(final / receipt_filename)};
    promote_latest(options.latest, predecessor, work, staging, root, key, checkpoint);

    // The archive and any requested pointer update are committed. Report cleanup
    // failure separately so callers can reconcile it without reclassifying the drop.
    if (moving && source)
    {
        FILE_DISPOSITION_INFO disposition{TRUE};
        location.export_cleanup_pending = !SetFileInformationByHandle(source->get(), FileDispositionInfo,
                                                                      &disposition, sizeof(disposition));
    }

    return location;
}

} // namespace dh::artifacts
