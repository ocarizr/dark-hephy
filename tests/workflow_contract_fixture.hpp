#pragma once

#include "src/language.hpp"
#include "src/workflow.hpp"
#include <CppUnitTest.h>
#include <algorithm>
#include <stdexcept>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
extern const dh::EngineAdapter adapters[2];
dh::Definition qa_definition();
} // namespace tests
