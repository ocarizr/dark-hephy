#pragma once

#include <filesystem>
#include <string_view>

namespace dh::artifacts::directory_detail
{
namespace fs = std::filesystem;

inline constexpr std::string_view private_directory = ".darkhephy-staging-v1";
inline constexpr std::string_view staging_marker = ".owner-v1";
inline constexpr std::string_view lock_filename = ".darkhephy-publish-v1.lock";
inline constexpr std::string_view builds_directory = "builds";
inline constexpr std::string_view latest_filename = "latest.json";
inline constexpr size_t latest_record_limit = 256;

void remove_orphan(const fs::path &path);
void recover_staging(const fs::path &staging);
void probe_rename(const fs::path &workspace);
void probe_replace(const fs::path &work);
std::string read_latest(const fs::path &root);
void advance_latest(const fs::path &work, const fs::path &root, const std::string &key);
} // namespace dh::artifacts::directory_detail
