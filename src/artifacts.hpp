#pragma once

#include "build.hpp"
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <string_view>

namespace dh::artifacts
{
inline constexpr std::string_view receipt_filename = "receipt.json";
inline constexpr std::string_view payload_directory = "files";

struct FileEvidence
{
    std::uint64_t bytes;
    std::string sha256;
    bool operator==(const FileEvidence &) const = default;
};

struct VerifiedProduct
{
    std::string type;
    std::filesystem::path stage;
    std::map<std::string, FileEvidence, std::less<>> files;
    std::optional<build::Identity> identity{};
    // Existing schema 1 drops in this namespace can be replayed under this historical type.
    std::optional<std::string> legacy_type{};
};

struct ProductKey
{
    std::string digest;
    bool operator==(const ProductKey &) const = default;
};

struct Receipt
{
    ProductKey key;
    std::filesystem::path directory;
};

std::string json_string(std::string_view value);
std::string identity_json(const build::Identity &identity);
std::filesystem::path resolve_destination(const std::filesystem::path &base,
                                          const std::filesystem::path &root, std::string_view configured);
bool contains_path(const std::filesystem::path &root, const std::filesystem::path &candidate);
void validate_path_component(std::string_view component);
#ifdef _WIN32
std::string sha256(std::string_view contents);
FileEvidence copy_verified_file(const std::filesystem::path &source, const std::filesystem::path &target,
                                const std::function<void()> &checkpoint);
#endif
FileEvidence measure(const std::filesystem::path &file, const std::function<void()> &checkpoint = {});
Receipt put_verified(const std::filesystem::path &destination, std::string_view store,
                     const VerifiedProduct &product, const std::function<void()> &checkpoint = {});
} // namespace dh::artifacts
