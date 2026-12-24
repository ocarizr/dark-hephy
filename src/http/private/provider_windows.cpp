#include "transfer_windows.hpp"
#include <algorithm>
#include <artifacts/contracts/file_readback.hpp>
#include <artifacts/contracts/publication_receipts.hpp>
#include <http/provider.hpp>
#include <limits>
#include <models/json.hpp>
#include <platform_contracts/legacy/paths.hpp>
#include <platform_contracts/windows_files.hpp>
#include <result/throwing_boundary.hpp>
#include <thread>

namespace fs = std::filesystem;

namespace dh::artifacts
{
using namespace platform::windows_files;
using platform::generic_path_utf8;
using platform::inspect_path;
using platform::PathKind;

namespace
{
using namespace http_detail;
constexpr int http_retry_limit = 3;
constexpr size_t http_metadata_limit = 256 * 1024;

void validate_http_settings(const HttpPublication &settings, bool has_archive, bool has_content_policy,
                            bool allow_loopback_fixture)
{
    const auto &options = settings.options;
    if (!valid_http_endpoint(options.endpoint, allow_loopback_fixture) ||
        !valid_http_field(options.digest_header) || !valid_http_field(options.size_header) ||
        !valid_http_field(options.metadata_field) ||
        (!options.file_field.empty() && !valid_http_field(options.file_field)) || !has_archive ||
        settings.metadata.size() < 2 || settings.metadata.size() > http_metadata_limit ||
        settings.metadata.front() != '{' || settings.metadata.back() != '}')
    {
        throw std::invalid_argument("Invalid HTTP publication settings");
    }

    for (const auto &[name, value] : options.headers)
    {
        if (!valid_custom_header(name, value) || (has_content_policy && name == report_digest_header))
        {
            throw std::invalid_argument("Invalid HTTP publication header");
        }
    }
}

struct ReceiptPaths
{
    fs::path pending;
    fs::path blocked;
    fs::path receipt;
    fs::path confirming;
};

bool replay_confirmation(const ReceiptPaths &markers, const std::string &summary, const ZipExport &archive,
                         const std::function<void()> &checkpoint)
{
    const auto verify_replay_source = [&] {
        if (archive.content_policy && measure(archive.path, checkpoint) != archive.archive)
        {
            throw std::runtime_error("HTTP publication source does not match the verified ZIP");
        }
    };
    if (dh::legacy::value_or_throw(inspect_path(markers.receipt)) != PathKind::Missing)
    {
        require_receipt_match(dh::legacy::value_or_throw(read_document(markers.receipt, summary.size())),
                              summary, "HTTP publication receipt conflicts with verified evidence");

        verify_replay_source();
        return true;
    }

    if (dh::legacy::value_or_throw(inspect_path(markers.confirming)) != PathKind::Missing)
    {
        require_receipt_match(dh::legacy::value_or_throw(read_document(markers.confirming, summary.size())),
                              summary, "Incomplete HTTP receipt requires operator reconciliation");

        verify_replay_source();
        dh::legacy::value_or_throw(rename_exclusive(markers.confirming, markers.receipt));
        return true;
    }

    if (dh::legacy::value_or_throw(inspect_path(markers.blocked)) != PathKind::Missing)
    {
        throw std::runtime_error("HTTP publication requires operator reconciliation");
    }

    return false;
}

constexpr std::string_view replayable = "idempotency-key-v1\n";

bool has_pending_transfer(const fs::path &pending, bool idempotency)
{
    const bool started = dh::legacy::value_or_throw(inspect_path(pending)) != PathKind::Missing;
    if (started &&
        (!idempotency || dh::legacy::value_or_throw(read_document(pending, replayable.size())) != replayable))
    {
        throw std::runtime_error("HTTP publication has an unconfirmed outcome; reconcile before resending");
    }

    return started;
}

void deliver(const HttpPublication &settings, const File &file, const FileEvidence &evidence,
             const std::optional<ContentQualification> &content_policy, const HttpWireBody &body,
             const std::string &key, std::wstring_view token, const std::function<void()> &checkpoint,
             const std::function<void()> &mark_pending, const ReceiptPaths &markers,
             const std::string &summary)
{
    for (int attempt = 0; attempt < (settings.idempotency ? http_retry_limit : 1); ++attempt)
    {
        switch (
            send_http(settings, file, evidence, content_policy, body, key, token, checkpoint, mark_pending))
        {
        case HttpOutcome::Confirmed:
            dh::legacy::value_or_throw(write_document(markers.confirming, summary));
            dh::legacy::value_or_throw(rename_exclusive(markers.confirming, markers.receipt));
            return;
        case HttpOutcome::Transient:
            if (settings.idempotency && attempt + 1 < http_retry_limit)
            {
                const auto wait = std::chrono::milliseconds(250 * (1 << attempt));
                std::this_thread::sleep_for(wait);
            }

            break;
        case HttpOutcome::Rejected:
            dh::legacy::value_or_throw(write_document(markers.blocked, "rejected\n"));
            throw std::runtime_error("HTTP publication rejected or conflicted; reconcile before resending");
        case HttpOutcome::InvalidConfirmation:
            dh::legacy::value_or_throw(write_document(markers.blocked, "invalid-confirmation\n"));
            throw std::runtime_error("HTTP response did not confirm the verified ZIP digest and size");
        }
    }

    throw std::runtime_error("HTTP publication transport failed; remote outcome is unconfirmed");
}

} // namespace

PublicationLocation HttpProvider::commit(const PublicationRequest &request, const VerifiedProduct &product,
                                         const std::function<void()> &checkpoint)
{
    validate_http_settings(settings, request.archive.has_value(), archive.content_policy.has_value(),
                           allow_loopback_fixture);
    const auto &options = settings.options;
    const auto &manifest = product.manifest();
    const auto content = content_identity(manifest);
    if (archive.content != content || archive.content_policy != manifest.strict_game->content_policy)
    {
        throw std::invalid_argument("HTTP publication requires the verified ZIP for the package");
    }

    const auto [key, filename, summary] =
        http_publication_receipt(request, manifest, archive, options, settings.metadata);
    const auto &evidence = archive.archive;
    const auto root = fs::absolute(settings.receipt_root).lexically_normal();
    if (GetDriveTypeW(root.root_path().c_str()) != DRIVE_FIXED)
    {
        throw std::invalid_argument("HTTP publication receiptRoot must use a fixed local drive");
    }

    const auto receipt_pins =
        dh::legacy::value_or_throw(DirectoryPins::open(root, validate_path_component, false));
    const auto lock = dh::legacy::value_or_throw(lock_store(root / (key + ".lock"), checkpoint));
    const ReceiptPaths markers{root / (key + ".pending"), root / (key + ".blocked"), root / (key + ".json"),
                               root / (key + ".confirming")};
    const PublicationLocation location{key, path_utf8(markers.receipt)};
    if (replay_confirmation(markers, summary, archive, checkpoint))
    {
        return location;
    }

    bool started = has_pending_transfer(markers.pending, settings.idempotency);
    const auto source_pins = dh::legacy::value_or_throw(
        DirectoryPins::open(archive.path.parent_path(), validate_path_component, false));
    const auto file =
        dh::legacy::value_or_throw(File::open(archive.path, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING));
    if (stream_open_file(file, archive.path, {}, checkpoint) != evidence)
    {
        throw std::runtime_error("HTTP publication source does not match the verified ZIP");
    }

    const auto body = make_http_body(settings, filename, key);
    const auto mark_pending = [&] {
        if (!started)
        {
            dh::legacy::value_or_throw(
                write_document(markers.pending, settings.idempotency ? replayable : "single-attempt\n"));
            started = true;
        }
    };

    const auto transfer = [&](std::wstring_view token) {
        deliver(settings, file, evidence, archive.content_policy, body, key, token, checkpoint, mark_pending,
                markers, summary);
    };

    if (bearer)
    {
        bearer(transfer);
    }
    else
    {
        transfer({});
    }

    return location;
}

} // namespace dh::artifacts
