#pragma once

#include <artifacts/verified_product.hpp>

namespace dh::artifacts
{
inline constexpr std::string_view lower_hex = "0123456789abcdef";
inline constexpr size_t sha256_bytes = 32;

bool is_digest(std::string_view text);
Result<void> verify_archive_stage(const VerifiedProduct &product,
                                  const std::function<Result<void>()> &checkpoint);
Result<void> require_artifact_host(const char *message);
Result<std::string> hash_artifact_text(std::string_view contents, const char *unavailable);

enum class DirectorySchema
{
    Legacy = 1,
    ResolvedBuild = 2,
};

std::string files_json(const FileInventory &files);
Result<std::string> provenance_json(const Origin &origin);
Result<std::string> directory_manifest(std::string_view store, const Manifest &manifest,
                                       DirectorySchema schema);
Result<ContentIdentity> identify_content(const Manifest &manifest);
Result<void> validate_inventory(const FileInventory &inventory);
} // namespace dh::artifacts
