#include "manifest_encoding.hpp"
#include <artifacts/contracts/publication_receipts.hpp>
#include <models/json.hpp>
#include <platform_contracts/publication_paths.hpp>

namespace dh::artifacts
{
Result<std::string> editor_bundle_receipt(const VerifiedProduct &product, const ZipExport &archive)
{
    auto host = require_artifact_host("UGS editor bundles require Windows");
    if (auto *error = host.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    const auto &manifest = product.manifest();
    constexpr auto mismatch = "UGS receipt requires a matching verified Editor bundle and ZIP";
    if (!std::holds_alternative<EditorBundle>(manifest.product) || !manifest.origin.editor_code_changelist ||
        !manifest.logical_name || !manifest.origin.build)
    {
        return Result<std::string>::failure({ErrorCode::InvalidInput, mismatch});
    }

    auto content = content_identity(manifest);
    if (auto *error = content.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    if (archive.content != *content.value_if())
    {
        return Result<std::string>::failure({ErrorCode::InvalidInput, mismatch});
    }

    auto identity = identity_json(*manifest.origin.build);
    if (auto *error = identity.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto provenance = provenance_json(manifest.origin);
    if (auto *error = provenance.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto name = zip_filename(*manifest.logical_name);
    if (auto *error = name.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    return Result<std::string>::success(
        "{\"schema\":1,\"product\":\"editor_bundle\",\"format\":\"ugs\",\"name\":" +
        json_string(*manifest.logical_name) + ",\"identity\":" + *identity.value_if() +
        *provenance.value_if() + ",\"archive\":{\"name\":" + json_string(*name.value_if()) + ",\"bytes\":" +
        std::to_string(archive.archive.bytes) + ",\"sha256\":" + json_string(archive.archive.sha256) +
        "},\"content_sha256\":" + json_string(archive.content.sha256) +
        ",\"files\":" + files_json(manifest.files) + "}\n");
}

namespace
{
std::string receipt_label(const std::filesystem::path &path)
{
    auto name = platform::generic_path_to_utf8(path);
    return name ? std::move(*name.value_if()) : "(unavailable path)";
}

Result<std::string> receipt_digest(std::string_view text)
{
    return hash_artifact_text(text, "Artifact receipt hashing is unavailable on this host");
}
} // namespace

Result<RawDropReceipt> raw_drop_receipt(std::string_view store, const Manifest &manifest, bool legacy)
{
    auto contents = directory_manifest(store, manifest,
                                       legacy ? DirectorySchema::Legacy : DirectorySchema::ResolvedBuild);
    if (auto *error = contents.error_if())
    {
        return Result<RawDropReceipt>::failure(std::move(*error));
    }

    if (contents.value_if()->size() >= UINT32_MAX - 256)
    {
        return Result<RawDropReceipt>::failure(
            {ErrorCode::InvalidInput, "Artifact manifest exceeds the supported size"});
    }

    auto key = receipt_digest(*contents.value_if());
    if (auto *error = key.error_if())
    {
        return Result<RawDropReceipt>::failure(std::move(*error));
    }

    auto receipt =
        "{\"key\":" + json_string(*key.value_if()) + ",\"manifest\":" + *contents.value_if() + "}\n";
    return Result<RawDropReceipt>::success(RawDropReceipt{std::move(*key.value_if()), std::move(receipt)});
}

Result<ArchiveDropReceipt> archive_drop_receipt(const PublicationRequest &request, const Manifest &manifest,
                                                const ZipExport &archive, std::string_view name)
{
    const auto &content = archive.content;
    auto build_manifest = directory_manifest(request.store, manifest, DirectorySchema::ResolvedBuild);
    if (auto *error = build_manifest.error_if())
    {
        return Result<ArchiveDropReceipt>::failure(std::move(*error));
    }

    auto key = receipt_digest(*build_manifest.value_if());
    if (auto *error = key.error_if())
    {
        return Result<ArchiveDropReceipt>::failure(std::move(*error));
    }

    auto manifest_text = *build_manifest.value_if() + '\n';
    auto digest = receipt_digest(manifest_text);
    if (auto *error = digest.error_if())
    {
        return Result<ArchiveDropReceipt>::failure(std::move(*error));
    }

    auto receipt_prefix =
        "{\"schema\":1,\"key\":" + json_string(*key.value_if()) +
        ",\"content_sha256\":" + json_string(content.sha256) +
        ",\"manifest_sha256\":" + json_string(*digest.value_if()) +
        ",\"archive\":{\"path\":" + json_string(name) +
        ",\"bytes\":" + std::to_string(archive.archive.bytes) +
        ",\"sha256\":" + json_string(archive.archive.sha256) + '}' +
        (archive.content_policy ? ",\"content_policy\":" + content_qualification_json(*archive.content_policy)
                                : "") +
        ",\"previous_latest_sha256\":";
    return Result<ArchiveDropReceipt>::success(
        ArchiveDropReceipt{std::move(*key.value_if()), std::move(manifest_text), std::move(receipt_prefix)});
}

std::string ArchiveDropReceipt::serialize(std::string_view predecessor) const
{
    return prefix + std::string(predecessor) + "}\n";
}

Result<std::optional<std::string>> ArchiveDropReceipt::predecessor(std::string_view receipt,
                                                                   std::string_view label) const
{
    constexpr std::string_view suffix = "}\n";
    if (!receipt.starts_with(prefix) || !receipt.ends_with(suffix) ||
        receipt.size() < prefix.size() + suffix.size())
    {
        return Result<std::optional<std::string>>::failure(
            {ErrorCode::DependencyFailure, "Conflicting committed archive receipt: " + std::string(label)});
    }

    const auto previous = receipt.substr(prefix.size(), receipt.size() - prefix.size() - suffix.size());
    if (previous == "null")
    {
        return Result<std::optional<std::string>>::success(std::nullopt);
    }

    constexpr auto digest_length = sha256_bytes * 2;
    if (previous.size() == digest_length + 2 && previous.front() == '"' && previous.back() == '"' &&
        is_digest(previous.substr(1, digest_length)))
    {
        return Result<std::optional<std::string>>::success(std::string(previous.substr(1, digest_length)));
    }

    return Result<std::optional<std::string>>::failure(
        {ErrorCode::DependencyFailure,
         "Conflicting latest predecessor in archive receipt: " + std::string(label)});
}

Result<HttpPublicationReceipt> http_publication_receipt(const PublicationRequest &request,
                                                        const Manifest &manifest, const ZipExport &archive,
                                                        const HttpOptions &options, std::string_view metadata)
{
    const auto policy_evidence =
        archive.content_policy ? content_qualification_json(*archive.content_policy) : std::string{};
    // The default naming call was evaluated even when the caller supplied a name.
    auto stem = default_logical_name(manifest.product, manifest.origin);
    if (auto *error = stem.error_if())
    {
        return Result<HttpPublicationReceipt>::failure(std::move(*error));
    }

    auto filename = zip_filename(request.logical_name.value_or(*stem.value_if()));
    if (auto *error = filename.error_if())
    {
        return Result<HttpPublicationReceipt>::failure(std::move(*error));
    }

    const auto &evidence = archive.archive;
    const auto &content = archive.content;
    auto destination = receipt_digest(options.endpoint);
    if (auto *error = destination.error_if())
    {
        return Result<HttpPublicationReceipt>::failure(std::move(*error));
    }

    const auto method = options.method == HttpMethod::Post ? "post" : "put";
    std::string header_identity;
    for (const auto &[name, value] : options.headers)
    {
        header_identity += json_string(name) + ':' + json_string(value) + '\n';
    }

    auto identity = identity_json(*manifest.origin.build);
    if (auto *error = identity.error_if())
    {
        return Result<HttpPublicationReceipt>::failure(std::move(*error));
    }

    auto provenance = provenance_json(manifest.origin);
    if (auto *error = provenance.error_if())
    {
        return Result<HttpPublicationReceipt>::failure(std::move(*error));
    }

    auto key = receipt_digest(
        "darkhephy-http-v1\n" + *destination.value_if() + '\n' + method + '\n' + *identity.value_if() + '\n' +
        content.sha256 + '\n' + evidence.sha256 + '\n' + *filename.value_if() + '\n' + options.file_field +
        '\n' + options.metadata_field + '\n' + (options.json ? "json\n" : "binary\n") + header_identity +
        std::string(metadata) + (policy_evidence.empty() ? "" : "\n" + policy_evidence) +
        *provenance.value_if());
    if (auto *error = key.error_if())
    {
        return Result<HttpPublicationReceipt>::failure(std::move(*error));
    }

    auto summary =
        "{\"schema\":1,\"provider\":\"http\",\"key\":" + json_string(*key.value_if()) +
        ",\"destination_sha256\":" + json_string(*destination.value_if()) +
        ",\"method\":" + json_string(method) + ",\"content_sha256\":" + json_string(content.sha256) +
        ",\"archive\":{\"name\":" + json_string(*filename.value_if()) +
        ",\"bytes\":" + std::to_string(evidence.bytes) + ",\"sha256\":" + json_string(evidence.sha256) + '}' +
        (policy_evidence.empty() ? "" : ",\"content_policy\":" + policy_evidence) + *provenance.value_if() +
        "}\n";
    return Result<HttpPublicationReceipt>::success(HttpPublicationReceipt{
        std::move(*key.value_if()), std::move(*filename.value_if()), std::move(summary)});
}

Result<void> require_receipt_match(std::string_view actual, std::string_view expected,
                                   std::string_view failure)
{
    if (actual != expected)
    {
        return Result<void>::failure({ErrorCode::DependencyFailure, std::string(failure)});
    }

    return Result<void>::success();
}

Result<std::optional<std::string>> verify_archive_replay(const ArchiveDropReceipt &receipt,
                                                         const FileEvidence &expected,
                                                         const ArchiveReplayReadback &readback,
                                                         const std::filesystem::path &archive_name,
                                                         const std::filesystem::path &directory)
{
    if (!readback.receipt || !readback.visit_entries || !readback.manifest || !readback.archive)
    {
        return Result<std::optional<std::string>>::failure(
            {ErrorCode::InvalidState, "Incomplete committed archive readback"});
    }

    const auto receipt_path = directory / receipt_filename;
    auto text = readback.receipt(receipt.prefix.size() + sha256_bytes * 2 + 4);
    if (auto *error = text.error_if())
    {
        return Result<std::optional<std::string>>::failure(std::move(*error));
    }

    auto predecessor = receipt.predecessor(*text.value_if(), receipt_label(receipt_path));
    if (!predecessor)
    {
        return predecessor;
    }

    const auto manifest_path = directory / archive_manifest_filename;
    const auto archive_path = directory / archive_name;
    auto visited = readback.visit_entries([&](const auto &path) {
        if (path != receipt_path && path != manifest_path && path != archive_path)
        {
            return Result<void>::failure(
                {ErrorCode::DependencyFailure,
                 "Unexpected entry in committed archive drop: " + receipt_label(path)});
        }

        return Result<void>::success();
    });
    if (auto *error = visited.error_if())
    {
        return Result<std::optional<std::string>>::failure(std::move(*error));
    }

    auto manifest = readback.manifest(receipt.manifest.size());
    if (auto *error = manifest.error_if())
    {
        return Result<std::optional<std::string>>::failure(std::move(*error));
    }

    const auto conflict = [&] {
        return Result<std::optional<std::string>>::failure(
            {ErrorCode::DependencyFailure,
             "Conflicting committed archive evidence: " + receipt_label(directory)});
    };
    if (*manifest.value_if() != receipt.manifest)
    {
        return conflict();
    }

    auto archive = readback.archive();
    if (auto *error = archive.error_if())
    {
        return Result<std::optional<std::string>>::failure(std::move(*error));
    }

    if (*archive.value_if() != expected)
    {
        return conflict();
    }

    return predecessor;
}
} // namespace dh::artifacts
