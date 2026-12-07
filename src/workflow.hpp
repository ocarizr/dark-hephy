#pragma once
#include "model.hpp"
#include <stdexcept>

namespace dh
{
std::vector<std::string> plan(const Definition &file, const std::string &name);
}
