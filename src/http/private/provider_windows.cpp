#include "transfer_windows.hpp"
#include <artifacts/contracts/file_readback.hpp>
#include <artifacts/contracts/publication_receipts.hpp>
#include <http/provider.hpp>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/windows_files.hpp>
#include <thread>

namespace fs = std::filesystem;

namespace dh::artifacts
{
using namespace platform::windows_files;
using platform::inspect_path;
using platform::PathKind;

namespace
{
using namespace http_detail;
constexpr int http_retry_limit = 3;
constexpr size_t http_metadata_limit = 256 * 1024;
constexpr std::string_view replayable = "idempotency-key-v1\n";
constexpr auto source_mismatch = "HTTP publication source does not match the verified ZIP";

Result<void> validate_http_settings(const HttpPublication &settings, bool has_archive,
                                    bool has_content_policy, bool allow_loopback_fixture)
{
    const auto &options = settings.options;
    if (!valid_http_endpoint(options.endpoint, allow_loopback_fixture) ||
        !valid_http_field(options.digest_header) || !valid_http_field(options.size_header) ||
        !valid_http_field(options.metadata_field) ||
        (!options.file_field.empty() && !valid_http_field(options.file_field)) || !has_archive ||
        settings.metadata.size() < 2 || settings.metadata.size() > http_metadata_limit ||
        settings.metadata.front() != '{' || settings.metadata.back() != '}')
    {
        return Result<void>::failure({ErrorCode::InvalidInput, "Invalid HTTP publication settings"});
    }

    for (const auto &[name, value] : options.headers)
    {
        if (!valid_custom_header(name, value) || (has_content_policy && name == report_digest_header))
        {
            return Result<void>::failure({ErrorCode::InvalidInput, "Invalid HTTP publication header"});
        }
    }

    return Result<void>::success();
}

struct ReceiptPaths
{
    fs::path pending;
    fs::path blocked;
    fs::path receipt;
    fs::path confirming;
};

Result<bool> present(const fs::path &path)
{
    auto kind = inspect_path(path);
    if (auto *error = kind.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    return Result<bool>::success(*kind.value_if() != PathKind::Missing);
}

Result<void> verify_http_receipt(const fs::path &path, const std::string &summary, std::string_view mismatch,
                                 const ZipExport &archive, const std::function<Result<void>()> &checkpoint)
{
    auto text = read_document(path, summary.size());
    if (auto *error = text.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto matched = require_receipt_match(*text.value_if(), summary, mismatch);
    if (auto *error = matched.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (archive.content_policy)
    {
        auto measured = measure(archive.path, checkpoint);
        if (auto *error = measured.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (*measured.value_if() != archive.archive)
        {
            return Result<void>::failure({ErrorCode::DependencyFailure, source_mismatch});
        }
    }

    return Result<void>::success();
}

Result<bool> replay_confirmation(const ReceiptPaths &markers, const std::string &summary,
                                 const ZipExport &archive, const std::function<Result<void>()> &checkpoint)
{
    auto confirmed = present(markers.receipt);
    if (auto *error = confirmed.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    if (*confirmed.value_if())
    {
        auto verified = verify_http_receipt(markers.receipt, summary,
                                            "HTTP publication receipt conflicts with verified evidence",
                                            archive, checkpoint);
        if (auto *error = verified.error_if())
        {
            return Result<bool>::failure(std::move(*error));
        }

        return Result<bool>::success(true);
    }

    auto confirming = present(markers.confirming);
    if (auto *error = confirming.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    if (*confirming.value_if())
    {
        auto verified = verify_http_receipt(markers.confirming, summary,
                                            "Incomplete HTTP receipt requires operator reconciliation",
                                            archive, checkpoint);
        if (auto *error = verified.error_if())
        {
            return Result<bool>::failure(std::move(*error));
        }

        auto renamed = rename_exclusive(markers.confirming, markers.receipt);
        if (auto *error = renamed.error_if())
        {
            return Result<bool>::failure(std::move(*error));
        }

        return Result<bool>::success(true);
    }

    auto blocked = present(markers.blocked);
    if (auto *error = blocked.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    if (*blocked.value_if())
    {
        return Result<bool>::failure(
            {ErrorCode::DependencyFailure, "HTTP publication requires operator reconciliation"});
    }

    return Result<bool>::success(false);
}

Result<bool> has_pending_transfer(const fs::path &pending, bool idempotency)
{
    auto started = present(pending);
    if (!started || !*started.value_if())
    {
        return started;
    }

    if (idempotency)
    {
        auto recorded = read_document(pending, replayable.size());
        if (auto *error = recorded.error_if())
        {
            return Result<bool>::failure(std::move(*error));
        }

        if (*recorded.value_if() == replayable)
        {
            return started;
        }
    }

    return Result<bool>::failure({ErrorCode::DependencyFailure,
                                  "HTTP publication has an unconfirmed outcome; reconcile before resending"});
}

Result<void> publish_confirmation(const ReceiptPaths &markers, const std::string &summary)
{
    auto recorded = write_document(markers.confirming, summary);
    if (auto *error = recorded.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return rename_exclusive(markers.confirming, markers.receipt);
}

Result<void> block_retry(const fs::path &path, std::string_view marker, std::string_view diagnostic)
{
    auto recorded = write_document(path, marker);
    if (auto *error = recorded.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::failure({ErrorCode::DependencyFailure, std::string(diagnostic)});
}

Result<void> deliver(const HttpPublication &settings, const File &file, const FileEvidence &evidence,
                     const std::optional<ContentQualification> &content_policy, const HttpWireBody &body,
                     const std::string &key, std::wstring_view token,
                     const std::function<Result<void>()> &checkpoint,
                     const std::function<Result<void>()> &mark_pending, const ReceiptPaths &markers,
                     const std::string &summary)
{
    for (int attempt = 0; attempt < (settings.idempotency ? http_retry_limit : 1); ++attempt)
    {
        auto sent =
            send_http(settings, file, evidence, content_policy, body, key, token, checkpoint, mark_pending);
        if (auto *error = sent.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        switch (*sent.value_if())
        {
        case HttpOutcome::Confirmed:
            return publish_confirmation(markers, summary);
        case HttpOutcome::Transient:
            if (settings.idempotency && attempt + 1 < http_retry_limit)
            {
                const auto wait = std::chrono::milliseconds(250 * (1 << attempt));
                std::this_thread::sleep_for(wait);
            }

            break;
        case HttpOutcome::Rejected:
            return block_retry(markers.blocked, "rejected\n",
                               "HTTP publication rejected or conflicted; reconcile before resending");
        case HttpOutcome::InvalidConfirmation:
            return block_retry(markers.blocked, "invalid-confirmation\n",
                               "HTTP response did not confirm the verified ZIP digest and size");
        }
    }

    return Result<void>::failure(
        {ErrorCode::DependencyFailure, "HTTP publication transport failed; remote outcome is unconfirmed"});
}

Result<void> send_verified(const HttpPublication &settings, const ZipExport &archive,
                           const HttpPublicationReceipt &receipt, const ReceiptPaths &markers,
                           const PublicationBearer &bearer, const std::function<Result<void>()> &checkpoint)
{
    const auto &[key, filename, summary] = receipt;
    const auto &evidence = archive.archive;
    auto pending = has_pending_transfer(markers.pending, settings.idempotency);
    if (auto *error = pending.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    bool started = *pending.value_if();
    auto source_pins = DirectoryPins::open(archive.path.parent_path(), validate_path_component, false);
    if (auto *error = source_pins.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto file = File::open(archive.path, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING);
    if (auto *error = file.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto measured = stream_open_file(*file.value_if(), archive.path, {}, checkpoint);
    if (auto *error = measured.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*measured.value_if() != evidence)
    {
        return Result<void>::failure({ErrorCode::DependencyFailure, source_mismatch});
    }

    const auto body = make_http_body(settings, filename, key);
    const auto mark_pending = [&] {
        if (started)
        {
            return Result<void>::success();
        }

        auto recorded =
            write_document(markers.pending, settings.idempotency ? replayable : "single-attempt\n");
        if (recorded)
        {
            started = true;
        }

        return recorded;
    };

    const auto transfer = [&](std::wstring_view token) {
        return deliver(settings, *file.value_if(), evidence, archive.content_policy, body, key, token,
                       checkpoint, mark_pending, markers, summary);
    };

    auto delivered = bearer ? bearer(transfer) : transfer({});
    if (auto *error = delivered.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::success();
}

} // namespace

Result<PublicationLocation> HttpProvider::commit(const PublicationRequest &request,
                                                 const VerifiedProduct &product,
                                                 const std::function<Result<void>()> &checkpoint)
{
    auto valid = validate_http_settings(settings, request.archive.has_value(),
                                        archive.content_policy.has_value(), allow_loopback_fixture);
    if (auto *error = valid.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    const auto &options = settings.options;
    const auto &manifest = product.manifest();
    auto content = content_identity(manifest);
    if (auto *error = content.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    if (archive.content != *content.value_if() ||
        archive.content_policy != manifest.strict_game->content_policy)
    {
        return Result<PublicationLocation>::failure(
            {ErrorCode::InvalidInput, "HTTP publication requires the verified ZIP for the package"});
    }

    auto receipt = http_publication_receipt(request, manifest, archive, options, settings.metadata);
    if (auto *error = receipt.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    const auto &key = receipt.value_if()->key;
    std::error_code status;
    const auto root = fs::absolute(settings.receipt_root, status).lexically_normal();
    if (status)
    {
        return Result<PublicationLocation>::failure(
            path_error(ErrorCode::IoFailure, status.message(), settings.receipt_root));
    }

    if (GetDriveTypeW(root.root_path().c_str()) != DRIVE_FIXED)
    {
        return Result<PublicationLocation>::failure(
            {ErrorCode::InvalidInput, "HTTP publication receiptRoot must use a fixed local drive"});
    }

    auto receipt_pins = DirectoryPins::open(root, validate_path_component, false);
    if (auto *error = receipt_pins.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    auto lock = lock_store(root / (key + ".lock"), checkpoint);
    if (auto *error = lock.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    const ReceiptPaths markers{root / (key + ".pending"), root / (key + ".blocked"), root / (key + ".json"),
                               root / (key + ".confirming")};
    auto reference = platform::path_to_utf8(markers.receipt);
    if (auto *error = reference.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    PublicationLocation location{key, std::move(*reference.value_if())};
    auto replay = replay_confirmation(markers, receipt.value_if()->text, archive, checkpoint);
    if (auto *error = replay.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    if (*replay.value_if())
    {
        return Result<PublicationLocation>::success(std::move(location));
    }

    auto sent = send_verified(settings, archive, *receipt.value_if(), markers, bearer, checkpoint);
    if (auto *error = sent.error_if())
    {
        return Result<PublicationLocation>::failure(std::move(*error));
    }

    return Result<PublicationLocation>::success(std::move(location));
}
} // namespace dh::artifacts
