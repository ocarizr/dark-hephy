#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <result/result.hpp>
#include <string>
#include <string_view>

namespace dh::artifacts
{
struct FileEvidence
{
    std::uint64_t bytes;
    std::string sha256;
    bool operator==(const FileEvidence &) const = default;
};

using FileInventory = std::map<std::string, FileEvidence, std::less<>>;

bool contains_path(const std::filesystem::path &root, const std::filesystem::path &candidate);
Result<bool> contains_physical_path(const std::filesystem::path &root,
                                    const std::filesystem::path &candidate);
Result<void> validate_path_component(std::string_view component);
Result<FileEvidence> measure(const std::filesystem::path &file,
                             const std::function<Result<void>()> &checkpoint = {});

Result<std::filesystem::path> authorize_destination(const std::filesystem::path &base,
                                                    const std::filesystem::path &root,
                                                    std::string_view configured);
Result<std::filesystem::path> resolve_destination(const std::filesystem::path &base,
                                                  const std::filesystem::path &root,
                                                  std::string_view configured);
} // namespace dh::artifacts
