#pragma once
#include <darkhephy/source_evidence/source_query.hpp>

namespace dh::source_control
{
std::filesystem::path git_project_root(const std::filesystem::path &descriptor);
std::optional<std::string> git_head_revision(const std::filesystem::path &root);
GitWorkspace inspect_git_workspace(const std::filesystem::path &root,
                                   const std::filesystem::path &executable);
} // namespace dh::source_control
