#include "../src/language.hpp"
#include <CppUnitTest.h>
#include <stdexcept>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
TEST_CLASS(LanguageTests)
{
  public:
    TEST_METHOD(EngineBindingPreservesPortableSteps)
    {
        auto unreal = dh::parse(
            R"(format 1 engine unreal { project = "My Game/Game.uproject" } pipeline qa { validate package })");
        auto studio =
            dh::parse(R"(format 1 engine studio { project = "Game" } pipeline qa { validate package })");
        Assert::IsTrue(studio.engine.provider == "studio");
        Assert::IsTrue(unreal.engine.project == "My Game/Game.uproject");
        Assert::IsTrue(studio.pipelines == unreal.pipelines);
    }

    TEST_METHOD(RejectsUnknownEdition)
    {
        Assert::ExpectException<std::invalid_argument>([] { dh::parse("format 2"); });
    }

    TEST_METHOD(AcceptsPackageSelectionBeforeEngine)
    {
        const auto file = dh::parse(R"(format 1
pipeline custom { package { scenes = ["night", "harbor"] strict = true boot = "harbor" } package }
engine unreal { scenes = { harbor = "/Game/Harbor" night = "/Game/Night" } project = "Game.uproject" }
)");
        Assert::AreEqual(size_t{2}, file.pipelines.at("custom").size());
    }

    TEST_METHOD(RejectsEmptyPipeline)
    {
        Assert::ExpectException<std::invalid_argument>(
            [] { dh::parse(R"(format 1 engine unreal { project = "X" } pipeline qa {})"); });
    }
};
} // namespace tests
