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
constexpr std::string_view payload_directory = "files";

Result<void> verify_receipt(const fs::path &directory, const std::string &expected,
                            const FileInventory &inventory, const std::function<Result<void>()> &checkpoint)
{
    const auto path = directory / receipt_filename;
    auto file = File::open(path, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING);
    if (auto *error = file.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    std::string actual(expected.size() + 1, '\0');
    DWORD count = 0;
    if (!ReadFile(file.value_if()->get(), actual.data(), static_cast<DWORD>(actual.size()), &count,
                  nullptr) ||
        count != expected.size() || std::string_view(actual).substr(0, count) != expected)
    {
        return Result<void>::failure(
            path_error(ErrorCode::DependencyFailure, "Conflicting committed artifact receipt", directory));
    }

    const auto files = directory / payload_directory;
    auto visited = visit_directory(directory, [&](const auto &entry) {
        if (entry != path && entry != files)
        {
            return Result<void>::failure(path_error(ErrorCode::DependencyFailure,
                                                    "Unexpected entry in committed artifact drop", entry));
        }

        return Result<void>::success();
    });
    if (!visited)
    {
        return visited;
    }

    return verify_artifact_tree(files, {}, inventory, checkpoint);
}

Result<void> stage_tree(const fs::path &work, const fs::path &source, const FileInventory &files,
                        const std::string &receipt, const std::function<Result<void>()> &checkpoint)
{
    const auto data = work / payload_directory;
    auto probed = probe_rename(work);
    if (auto *error = probed.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto created = create_store_directory(data);
    if (auto *error = created.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto copied = verify_artifact_tree(source, data, files, checkpoint);
    if (auto *error = copied.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto verified = verify_artifact_tree(data, {}, files, checkpoint);
    if (auto *error = verified.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto written = write_document(work / receipt_filename, receipt);
    if (auto *error = written.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return checkpoint ? checkpoint() : Result<void>::success();
}

Result<std::optional<PublicationLocation>> replay_tree(const fs::path &root, const fs::path &staging,
                                                       const fs::path &stage, const RawDropReceipt &receipt,
                                                       const FileInventory &files, DirectoryPins &pins,
                                                       const std::function<Result<void>()> &checkpoint)
{
    const auto directory = root / receipt.key;
    auto kind = inspect_path(directory);
    if (auto *error = kind.error_if())
    {
        return Result<std::optional<PublicationLocation>>::failure(std::move(*error));
    }

    if (*kind.value_if() == PathKind::Missing)
    {
        return Result<std::optional<PublicationLocation>>::success(std::nullopt);
    }

    if (*kind.value_if() != PathKind::Directory)
    {
        return Result<std::optional<PublicationLocation>>::failure(
            path_error(ErrorCode::DependencyFailure, "Conflicting artifact commit path", directory));
    }

    auto pin = pins.pin(directory);
    if (auto *error = pin.error_if())
    {
        return Result<std::optional<PublicationLocation>>::failure(std::move(*error));
    }

    auto verified = verify_receipt(directory, receipt.text, files, checkpoint);
    if (auto *error = verified.error_if())
    {
        return Result<std::optional<PublicationLocation>>::failure(std::move(*error));
    }

    auto source = verify_artifact_tree(stage, {}, files, checkpoint);
    if (auto *error = source.error_if())
    {
        return Result<std::optional<PublicationLocation>>::failure(std::move(*error));
    }

    auto recovered = recover_staging(staging);
    if (auto *error = recovered.error_if())
    {
        return Result<std::optional<PublicationLocation>>::failure(std::move(*error));
    }

    auto location = locate_receipt(receipt.key, directory);
    if (auto *error = location.error_if())
    {
        return Result<std::optional<PublicationLocation>>::failure(std::move(*error));
    }

    return Result<std::optional<PublicationLocation>>::success(std::move(*location.value_if()));
}

Result<PublicationLocation> commit_new_drop(const fs::path &root, const fs::path &staging,
                                            const fs::path &stage, const RawDropReceipt &receipt,
                                            const FileInventory &files, DirectoryPins &pins,
                                            const std::function<Result<void>()> &checkpoint)
{
    auto recovered = recover_staging(staging);
    if (auto *error = recovered.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    const auto work = staging / receipt.key;
    const auto final = root / receipt.key;
    auto claimed = create_store_directory(work, "Could not claim private artifact staging");
    if (auto *error = claimed.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    auto staged = stage_tree(work, stage, files, receipt.text, checkpoint);
    if (auto *error = staged.error_if())
    {
        // The next lock holder can recover leftover, marked staging.
        auto cleanup = remove_orphan(work);
        if (!cleanup)
        {
            error->message += "; cannot remove incomplete artifact staging";
        }

        return Result<PublicationLocation>::failure(std::move(*error));
    }

    auto committed = commit_directory(work, final);
    if (auto *error = committed.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    auto pinned = pins.pin(final);
    if (auto *error = pinned.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    auto verified = verify_receipt(final, receipt.text, files, {});
    if (auto *error = verified.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    return locate_receipt(receipt.key, final);
}

} // namespace

Result<PublicationLocation> DirectoryProvider::commit(const PublicationRequest &request,
                                                      const VerifiedProduct &product,
                                                      const std::function<Result<void>()> &checkpoint)
{
    if (request.archive)
    {
        return commit_archive(request, product, checkpoint);
    }

    const auto &manifest = product.manifest();
    const auto &files = manifest.files;
    auto record = raw_drop_receipt(request.store, manifest, false);
    if (auto *error = record.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    const auto &receipt = *record.value_if();
    auto resolved = platform::absolute_publication_path(destination);
    if (auto *error = resolved.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    const auto &root = *resolved.value_if();
    auto checked = check_artifact_directories(root, false);
    if (auto *error = checked.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    auto pins = DirectoryPins::open(root, validate_path_component);
    if (auto *error = pins.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    auto lock = lock_store(root / lock_filename, checkpoint);
    if (auto *error = lock.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    const auto staging = root / private_directory;
    auto ready = prepare_store_directory(staging, *pins.value_if());
    if (auto *error = ready.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    auto stage = platform::absolute_publication_path(product.stage());
    if (auto *error = stage.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    auto current =
        replay_tree(root, staging, *stage.value_if(), receipt, files, *pins.value_if(), checkpoint);
    if (auto *error = current.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    if (*current.value_if())
    {
        return Result<PublicationLocation>::success(std::move(**current.value_if()));
    }

    if (product.allows_legacy_directory_replay())
    {
        auto old_receipt = raw_drop_receipt(request.store, manifest, true);
        if (auto *error = old_receipt.error_if())
        {
            return Result<PublicationLocation>::failure(std::move(*error));
        }

        auto legacy = replay_tree(root, staging, *stage.value_if(), *old_receipt.value_if(), files,
                                  *pins.value_if(), checkpoint);
        if (auto *error = legacy.error_if())
        {
            return Result<PublicationLocation>::failure(std::move(*error));
        }

        if (*legacy.value_if())
        {
            return Result<PublicationLocation>::success(std::move(**legacy.value_if()));
        }
    }

    return commit_new_drop(root, staging, *stage.value_if(), receipt, files, *pins.value_if(), checkpoint);
}

} // namespace dh::artifacts
