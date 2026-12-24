#pragma once

#include <artifacts/models/file_evidence.hpp>

#include <memory>
#include <result/result.hpp>
#include <span>

namespace dh::platform::windows_files
{
class File;
} // namespace dh::platform::windows_files

namespace dh::artifacts
{
Result<void> check_artifact_directories(const std::filesystem::path &path, bool must_exist);

struct FileHash
{
    virtual ~FileHash() = default;
    virtual Result<void> add(std::span<const unsigned char> bytes) = 0;
    virtual Result<std::string> finish() = 0;
};

inline constexpr size_t sha256_text_length = 64;
bool is_digest(std::string_view text);
Result<void> verify_artifact_tree(const std::filesystem::path &from, const std::filesystem::path &to,
                                  const FileInventory &files,
                                  const std::function<Result<void>()> &checkpoint);
Result<std::unique_ptr<FileHash>> open_file_hash();
Result<std::string> sha256(std::string_view contents);
Result<FileEvidence> copy_verified_file(const std::filesystem::path &source,
                                        const std::filesystem::path &target,
                                        const std::function<Result<void>()> &checkpoint);
Result<FileEvidence> stream_open_file(const platform::windows_files::File &read,
                                      const std::filesystem::path &source,
                                      const std::filesystem::path &target,
                                      const std::function<Result<void>()> &checkpoint);
} // namespace dh::artifacts
