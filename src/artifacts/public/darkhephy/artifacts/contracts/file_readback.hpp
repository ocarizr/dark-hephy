#pragma once

#include "darkhephy/artifacts/artifact_file_evidence.hpp"

#include <memory>
#include <span>

namespace dh::platform::windows_files
{
class File;
} // namespace dh::platform::windows_files

namespace dh::artifacts
{
void check_artifact_directories(const std::filesystem::path &path, bool must_exist);

struct FileHash
{
    virtual ~FileHash() = default;
    virtual void add(std::span<const unsigned char> bytes) = 0;
    virtual std::string finish() = 0;
};

inline constexpr size_t sha256_text_length = 64;
bool is_digest(std::string_view text);
void verify_artifact_tree(const std::filesystem::path &from, const std::filesystem::path &to,
                          const FileInventory &files, const std::function<void()> &checkpoint);
std::unique_ptr<FileHash> open_file_hash();
std::string sha256(std::string_view contents);
FileEvidence copy_verified_file(const std::filesystem::path &source, const std::filesystem::path &target,
                                const std::function<void()> &checkpoint);
FileEvidence stream_open_file(const platform::windows_files::File &read, const std::filesystem::path &source,
                              const std::filesystem::path &target, const std::function<void()> &checkpoint);
} // namespace dh::artifacts
