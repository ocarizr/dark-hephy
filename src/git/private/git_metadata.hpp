#pragma once
#include <darkhephy/git/git_source.hpp>

namespace dh::source_control::git_detail
{
struct Repository
{
    std::filesystem::path directory;
    std::filesystem::path common;
};

Repository repository(const std::filesystem::path &root);
} // namespace dh::source_control::git_detail
