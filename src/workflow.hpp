#pragma once
#include "model.hpp"
#include <stdexcept>

namespace dh
{
inline constexpr auto preflight_workflow = "preflight";
inline constexpr auto validate_workflow = "validate";
inline constexpr auto test_workflow = "test";
inline constexpr auto package_workflow = "package";

std::vector<std::string> plan(const Definition &file, const std::string &name);
} // namespace dh
