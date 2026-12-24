#pragma once

#include <application/command_ports.hpp>
#include <iosfwd>
#include <span>
#include <string>

namespace dh::cli
{
int command_line(std::span<const std::string> args, const application::Commands &application,
                 std::ostream &out, std::ostream &error, Result<void> (*binary_output)() = nullptr);
} // namespace dh::cli
