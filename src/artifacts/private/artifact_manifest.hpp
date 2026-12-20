#pragma once

#include "darkhephy/artifacts/verified_product.hpp"

namespace dh::artifacts
{
inline constexpr std::string_view lower_hex = "0123456789abcdef";
inline constexpr size_t sha256_bytes = 32;

bool is_digest(std::string_view text);
void require_artifact_host(const char *message);
std::string hash_artifact_text(std::string_view contents, const char *unavailable);

enum class DirectorySchema
{
    Legacy = 1,
    ResolvedBuild = 2,
};

std::string files_json(const FileInventory &files);
std::string provenance_json(const Origin &origin);
std::string directory_manifest(std::string_view store, const Manifest &manifest, DirectorySchema schema);
ContentIdentity identify_content(const Manifest &manifest);
void validate_inventory(const FileInventory &inventory);
} // namespace dh::artifacts
