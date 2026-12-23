#pragma once

#include "repository_metadata.hpp"
#include <platform_contracts/process.hpp>
#include <set>
#include <vector>

namespace dh::source_control::git_detail
{
Result<std::filesystem::path> reserve_observation_directory(const std::filesystem::path &workspace);
Result<std::string> checked_output(const std::filesystem::path &git, const platform::ProcessContext &context,
                                   const std::filesystem::path &log, std::span<const std::string> arguments);
Result<void> copy_scratch(const std::filesystem::path &from, const std::filesystem::path &to);
Result<void> copy_if_present(const std::filesystem::path &from, const std::filesystem::path &to);
Result<void> write_scratch(const std::filesystem::path &path, std::string_view bytes);
Result<std::vector<std::string_view>> records(std::string_view output);

Result<std::set<std::string>> configure_observation(const std::filesystem::path &git,
                                                    const std::filesystem::path &scratch,
                                                    const std::filesystem::path &root,
                                                    const std::filesystem::path &config,
                                                    const platform::ProcessContext &context,
                                                    std::vector<std::string> &arguments);

Result<void> verify_attributes(const std::filesystem::path &git, const std::filesystem::path &scratch,
                               const platform::ProcessContext &context, std::vector<std::string> arguments,
                               const std::set<std::string> &filters,
                               const std::vector<std::string_view> &index);
} // namespace dh::source_control::git_detail
