#pragma once

#include <artifacts/publication_provider.hpp>
#include <filesystem>
#include <platform_contracts/windows_files.hpp>
#include <result/result.hpp>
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

Result<void> create_store_directory(const fs::path &path, std::string_view claim = {});
Result<void> prepare_store_directory(const fs::path &directory, platform::windows_files::DirectoryPins &pins);
Result<void> visit_directory(const fs::path &directory,
                             const std::function<Result<void>(const fs::path &)> &visit);
Result<void> commit_directory(const fs::path &from, const fs::path &to);
Result<PublicationLocation> locate_receipt(const std::string &key, const fs::path &directory);
Result<void> remove_orphan(const fs::path &path);
Result<void> recover_staging(const fs::path &staging);
Result<void> probe_rename(const fs::path &workspace);
Result<void> probe_replace(const fs::path &work);
Result<std::string> read_latest(const fs::path &root);
Result<void> advance_latest(const fs::path &work, const fs::path &root, const std::string &key);
} // namespace dh::artifacts::directory_detail
