#pragma once

#include <CppUnitTest.h>
#include <algorithm>
#include <execution/step_execution.hpp>
#include <language/definition_binding.hpp>
#include <stdexcept>
#include <test_support/result_test/assertions.hpp>
#include <workflow/planning.hpp>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace dh
{
inline int execute_plan(const ResolvedPlan &plan,
                        const std::function<int(const ResolvedStep &, size_t)> &perform,
                        const std::function<void(const EnvironmentPlan &)> &verify = {})
{
    const auto adapt = [&](execution::Step &step) { return perform(step.resolved(), step.index()); };
    const auto result = execution::execute(
        plan,
        {.verify_environment = verify, .secret = adapt, .editor = adapt, .publish = adapt, .engine = adapt});
    if (result.failure)
    {
        std::rethrow_exception(result.failure);
    }

    return result.exit_code;
}
} // namespace dh

namespace tests
{
using dh::testing::expect_failure;
using dh::testing::expect_value;

extern const dh::EngineAdapter adapters[2];
dh::Definition qa_definition();
} // namespace tests
