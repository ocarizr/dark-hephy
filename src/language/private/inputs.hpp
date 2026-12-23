#pragma once
#include <language/definition_binding.hpp>

namespace dh::language
{
Result<void> apply_inputs(Definition &file, const Inputs &inputs);
}
