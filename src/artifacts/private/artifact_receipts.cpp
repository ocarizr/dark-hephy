#include "artifact_receipts.hpp"
#include "artifact_manifest.hpp"
#include "darkhephy/artifacts/publication_providers.hpp"
#include <darkhephy/models/json.hpp>
#include <stdexcept>

namespace dh::artifacts
{
std::string editor_bundle_receipt(const VerifiedProduct &product, const ZipExport &archive)
{
    require_artifact_host("UGS editor bundles require Windows");
    const auto &manifest = product.manifest();
    if (!std::holds_alternative<EditorBundle>(manifest.product) || !manifest.origin.editor_code_changelist ||
        !manifest.logical_name || !manifest.origin.build || archive.content != content_identity(manifest))
    {
        throw std::invalid_argument("UGS receipt requires a matching verified Editor bundle and ZIP");
    }

    return "{\"schema\":1,\"product\":\"editor_bundle\",\"format\":\"ugs\",\"name\":" +
           json_string(*manifest.logical_name) + ",\"identity\":" + identity_json(*manifest.origin.build) +
           provenance_json(manifest.origin) +
           ",\"archive\":{\"name\":" + json_string(zip_filename(*manifest.logical_name)) +
           ",\"bytes\":" + std::to_string(archive.archive.bytes) +
           ",\"sha256\":" + json_string(archive.archive.sha256) +
           "},\"content_sha256\":" + json_string(archive.content.sha256) +
           ",\"files\":" + files_json(manifest.files) + "}\n";
}

namespace
{
std::string receipt_label(const std::filesystem::path &path)
{
    const auto name = path.generic_u8string();
    return {name.begin(), name.end()};
}

std::string receipt_digest(std::string_view text)
{
    return hash_artifact_text(text, "Artifact receipt hashing is unavailable on this host");
}
} // namespace

RawDropReceipt raw_drop_receipt(std::string_view store, const Manifest &manifest, bool legacy)
{
    const auto contents = directory_manifest(
        store, manifest, legacy ? DirectorySchema::Legacy : DirectorySchema::ResolvedBuild);
    if (contents.size() >= UINT32_MAX - 256)
    {
        throw std::invalid_argument("Artifact manifest exceeds the supported size");
    }

    auto key = receipt_digest(contents);
    auto receipt = "{\"key\":" + json_string(key) + ",\"manifest\":" + contents + "}\n";
    return {std::move(key), std::move(receipt)};
}

ArchiveDropReceipt archive_drop_receipt(const PublicationRequest &request, const Manifest &manifest,
                                        const ZipExport &archive, std::string_view name)
{
    const auto &content = archive.content;
    const auto build_manifest = directory_manifest(request.store, manifest, DirectorySchema::ResolvedBuild);
    const auto key = receipt_digest(build_manifest);
    const auto manifest_text = build_manifest + '\n';
    const auto receipt_prefix =
        "{\"schema\":1,\"key\":" + json_string(key) + ",\"content_sha256\":" + json_string(content.sha256) +
        ",\"manifest_sha256\":" + json_string(receipt_digest(manifest_text)) +
        ",\"archive\":{\"path\":" + json_string(name) +
        ",\"bytes\":" + std::to_string(archive.archive.bytes) +
        ",\"sha256\":" + json_string(archive.archive.sha256) + '}' +
        (archive.content_policy ? ",\"content_policy\":" + content_qualification_json(*archive.content_policy)
                                : "") +
        ",\"previous_latest_sha256\":";
    return {key, manifest_text, receipt_prefix};
}

std::string ArchiveDropReceipt::serialize(std::string_view predecessor) const
{
    return prefix + std::string(predecessor) + "}\n";
}

std::optional<std::string> ArchiveDropReceipt::predecessor(std::string_view receipt,
                                                           std::string_view label) const
{
    constexpr std::string_view suffix = "}\n";
    if (!receipt.starts_with(prefix) || !receipt.ends_with(suffix))
    {
        throw std::runtime_error("Conflicting committed archive receipt: " + std::string(label));
    }

    const auto previous = receipt.substr(prefix.size(), receipt.size() - prefix.size() - suffix.size());
    if (previous == "null")
    {
        return std::nullopt;
    }

    constexpr auto digest_length = sha256_bytes * 2;
    if (previous.size() == digest_length + 2 && previous.front() == '"' && previous.back() == '"' &&
        is_digest(previous.substr(1, digest_length)))
    {
        return std::string(previous.substr(1, digest_length));
    }

    throw std::runtime_error("Conflicting latest predecessor in archive receipt: " + std::string(label));
}

HttpPublicationReceipt http_publication_receipt(const PublicationRequest &request, const Manifest &manifest,
                                                const ZipExport &archive, const HttpOptions &options,
                                                std::string_view metadata)
{
    const auto policy_evidence =
        archive.content_policy ? content_qualification_json(*archive.content_policy) : std::string{};
    const auto filename =
        zip_filename(request.logical_name.value_or(default_logical_name(manifest.product, manifest.origin)));
    const auto &evidence = archive.archive;
    const auto &content = archive.content;
    const auto destination = receipt_digest(options.endpoint);
    const auto method = options.method == HttpMethod::Post ? "post" : "put";
    std::string header_identity;
    for (const auto &[name, value] : options.headers)
    {
        header_identity += json_string(name) + ':' + json_string(value) + '\n';
    }

    const auto key = receipt_digest(
        "darkhephy-http-v1\n" + destination + '\n' + method + '\n' + identity_json(*manifest.origin.build) +
        '\n' + content.sha256 + '\n' + evidence.sha256 + '\n' + filename + '\n' + options.file_field + '\n' +
        options.metadata_field + '\n' + (options.json ? "json\n" : "binary\n") + header_identity +
        std::string(metadata) + (policy_evidence.empty() ? "" : "\n" + policy_evidence) +
        provenance_json(manifest.origin));
    const auto summary =
        "{\"schema\":1,\"provider\":\"http\",\"key\":" + json_string(key) +
        ",\"destination_sha256\":" + json_string(destination) + ",\"method\":" + json_string(method) +
        ",\"content_sha256\":" + json_string(content.sha256) +
        ",\"archive\":{\"name\":" + json_string(filename) + ",\"bytes\":" + std::to_string(evidence.bytes) +
        ",\"sha256\":" + json_string(evidence.sha256) + '}' +
        (policy_evidence.empty() ? "" : ",\"content_policy\":" + policy_evidence) +
        provenance_json(manifest.origin) + "}\n";
    return {key, filename, summary};
}

void require_receipt_match(std::string_view actual, std::string_view expected, std::string_view failure)
{
    if (actual != expected)
    {
        throw std::runtime_error(std::string(failure));
    }
}

std::optional<std::string> verify_archive_replay(const ArchiveDropReceipt &receipt,
                                                 const FileEvidence &expected,
                                                 const ArchiveReplayReadback &readback,
                                                 const std::filesystem::path &archive_name,
                                                 const std::filesystem::path &directory)
{
    const auto receipt_path = directory / receipt_filename;
    const auto predecessor = receipt.predecessor(
        readback.receipt(receipt.prefix.size() + sha256_bytes * 2 + 4), receipt_label(receipt_path));
    const auto manifest_path = directory / archive_manifest_filename;
    const auto archive_path = directory / archive_name;
    readback.visit_entries([&](const auto &path) {
        if (path != receipt_path && path != manifest_path && path != archive_path)
        {
            throw std::runtime_error("Unexpected entry in committed archive drop: " + receipt_label(path));
        }
    });
    if (readback.manifest(receipt.manifest.size()) != receipt.manifest || readback.archive() != expected)
    {
        throw std::runtime_error("Conflicting committed archive evidence: " + receipt_label(directory));
    }

    return predecessor;
}

} // namespace dh::artifacts
