#pragma once

#include <result/result.hpp>
#include <string>
#include <string_view>

namespace dh::ugs
{
enum class UgsArchiveSyntax
{
    Legacy,
    Modern,
};

Result<std::string> configure_ugs_archive(std::string_view config, std::string_view project,
                                          std::string_view archive,
                                          UgsArchiveSyntax syntax = UgsArchiveSyntax::Legacy);
} // namespace dh::ugs
