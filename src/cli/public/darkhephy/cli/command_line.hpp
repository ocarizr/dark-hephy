#pragma once

#include "darkhephy/application/application_commands.hpp"
#include <iosfwd>
#include <span>
#include <string>

namespace dh::cli
{
int command_line(std::span<const std::string> args, const application::Commands &application,
                 std::ostream &out, std::ostream &error, void (*binary_output)() = nullptr);
} // namespace dh::cli
