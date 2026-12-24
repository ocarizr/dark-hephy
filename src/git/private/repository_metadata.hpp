#pragma once
#include <git/source.hpp>

namespace dh::source_control::git_detail
{
struct Repository
{
    std::filesystem::path directory;
    std::filesystem::path common;
};

Error metadata_error(std::string_view operation, const std::error_code &status);
Result<bool> entry_exists(const std::filesystem::path &path);
Result<std::optional<Repository>> repository(const std::filesystem::path &root);
} // namespace dh::source_control::git_detail
