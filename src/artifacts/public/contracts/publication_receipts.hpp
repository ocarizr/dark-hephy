#pragma once

#include <artifacts/archive_replay.hpp>
#include <artifacts/publication_provider.hpp>
#include <artifacts/verified_archive.hpp>

namespace dh::artifacts
{
inline constexpr std::string_view receipt_filename = "receipt.json";
inline constexpr std::string_view archive_manifest_filename = "manifest.json";

struct RawDropReceipt
{
    std::string key;
    std::string text;
};

Result<RawDropReceipt> raw_drop_receipt(std::string_view store, const Manifest &manifest, bool legacy);
Result<ArchiveDropReceipt> archive_drop_receipt(const PublicationRequest &request, const Manifest &manifest,
                                                const ZipExport &archive, std::string_view name);

struct HttpPublicationReceipt
{
    std::string key;
    std::string filename;
    std::string text;
};

Result<HttpPublicationReceipt> http_publication_receipt(const PublicationRequest &request,
                                                        const Manifest &manifest, const ZipExport &archive,
                                                        const HttpOptions &options,
                                                        std::string_view metadata);

Result<void> require_receipt_match(std::string_view actual, std::string_view expected,
                                   std::string_view failure);

} // namespace dh::artifacts
