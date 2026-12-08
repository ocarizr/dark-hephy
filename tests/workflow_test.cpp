#include "../src/unreal.hpp"
#include "../src/workflow.hpp"
#include <CppUnitTest.h>
#include <stdexcept>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
namespace
{
constexpr dh::Capability studio_capabilities[]{dh::Capability::AssetValidation,
                                               dh::Capability::DevelopmentPackage};
constexpr dh::EngineAdapter studio_adapter{"studio", studio_capabilities};
constexpr dh::EngineAdapter adapters[]{dh::unreal_adapter, studio_adapter};

dh::Definition qa_definition()
{
    return {{std::string(dh::unreal_adapter.provider), "Game.uproject"},
            {{"qa", {dh::Operation::Validate, dh::Operation::Package}}}};
}
} // namespace

TEST_CLASS(WorkflowTests)
{
  public:
    TEST_METHOD(PreflightBuildsValidatesAndTestsInOrder)
    {
        const std::vector<dh::ResolvedStep> expected{
            {dh::Operation::BuildEditor, {dh::Capability::EditorBuild}},
            {dh::Operation::Validate, {dh::Capability::AssetValidation}},
            {dh::Operation::Test, {dh::Capability::AutomationTests}}};
        const auto preview =
            dh::plan(qa_definition(), dh::preflight_workflow, adapters, dh::HostTarget::Linux);
        Assert::IsTrue(preview.steps() == expected);
        Assert::IsTrue(preview.target() == dh::HostTarget::Linux);
    }

    TEST_METHOD(ChangingOnlyEngineResourcePreservesPortableStepsAndExecutionOrder)
    {
        auto file = qa_definition();
        const auto unreal = dh::plan(file, "qa", adapters, dh::HostTarget::Windows);
        file.engine = {"studio", "Game"};
        const auto studio = dh::plan(file, "qa", adapters, dh::HostTarget::Windows);

        const std::vector<dh::ResolvedStep> expected{
            {dh::Operation::Validate, {dh::Capability::AssetValidation}},
            {dh::Operation::Package, {dh::Capability::DevelopmentPackage}}};
        Assert::IsTrue(unreal.engine().provider == dh::unreal_adapter.provider);
        Assert::IsTrue(studio.engine().provider == studio_adapter.provider);
        Assert::IsTrue(unreal.steps() == expected);
        Assert::IsTrue(studio.steps() == unreal.steps());
        std::vector<dh::ResolvedStep> executed;
        const auto status = dh::execute_plan(studio, [&](const dh::ResolvedStep &step, size_t index) {
            Assert::AreEqual(executed.size() + 1, index);
            executed.push_back(step);
            return 0;
        });
        Assert::AreEqual(0, status);
        Assert::IsTrue(executed == studio.steps());
    }

    TEST_METHOD(MissingLaterCapabilityPreventsAnyOperation)
    {
        auto file = qa_definition();
        file.engine = {"studio", "Game"};
        file.pipelines.at("qa").push_back(dh::Operation::Test);

        size_t started = 0;
        std::string diagnostic;
        try
        {
            const auto resolved = dh::plan(file, "qa", adapters, dh::HostTarget::Windows);
            dh::execute_plan(resolved, [&](const dh::ResolvedStep &, size_t) {
                ++started;
                return 0;
            });
        }
        catch (const std::invalid_argument &error)
        {
            diagnostic = error.what();
        }

        Assert::IsTrue(diagnostic ==
                       "Engine provider studio cannot perform test: missing capability automation_tests");
        Assert::AreEqual(size_t{0}, started);
    }

    TEST_METHOD(UnknownWorkflowFails)
    {
        Assert::ExpectException<std::invalid_argument>(
            [] { dh::plan(qa_definition(), "missing", adapters, dh::HostTarget::Windows); });
    }
};
} // namespace tests
