#include "../src/workflow.hpp"
#include <CppUnitTest.h>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
TEST_CLASS(WorkflowTests)
{
  public:
    TEST_METHOD(PreflightBuildsValidatesAndTestsInOrder)
    {
        const std::vector<std::string> expected{"build_editor", "validate", "test"};
        Assert::IsTrue(dh::plan({}, "preflight") == expected);
    }

    TEST_METHOD(CustomPipelinePreservesOrder)
    {
        dh::Definition file{{"unreal", "Game.uproject"}, {{"qa", {"validate", "package"}}}};
        Assert::IsTrue(dh::plan(file, "qa") == file.pipelines.at("qa"));
    }

    TEST_METHOD(UnknownWorkflowFails)
    {
        Assert::ExpectException<std::invalid_argument>([] { dh::plan({}, "missing"); });
    }
};
} // namespace tests
