#pragma once

#include <filesystem>
#include <result/result.hpp>
#include <string>
#include <string_view>

namespace dh::language
{
Result<std::filesystem::path> source_path(std::string_view path);
Result<std::string> display_path(const std::filesystem::path &path);
} // namespace dh::language
