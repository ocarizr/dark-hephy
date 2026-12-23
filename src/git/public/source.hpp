#pragma once
#include <result/result.hpp>
#include <source_evidence/query.hpp>

namespace dh::source_control
{
Result<std::optional<std::filesystem::path>> git_project_root(const std::filesystem::path &descriptor);
Result<std::optional<std::string>> git_head_revision(const std::filesystem::path &root);
GitWorkspace inspect_git_workspace(const std::filesystem::path &root,
                                   const std::filesystem::path &executable);
} // namespace dh::source_control
