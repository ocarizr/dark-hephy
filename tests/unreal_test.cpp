#include "../src/unreal.hpp"
#include <CppUnitTest.h>
#include <algorithm>
#include <stdexcept>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
TEST_CLASS(UnrealTests)
{
  public:
    TEST_METHOD(ProjectAndArchivePathsAreSingleArguments)
    {
        auto args = dh::package_arguments("My Game/Game.uproject", "My Products", dh::HostTarget::Windows);
        for (std::string arg : {"-project=My Game/Game.uproject", "-archive", "-archivedirectory=My Products",
                                "-platform=Win64"})
        {
            Assert::IsTrue(std::find(args.begin(), args.end(), arg) != args.end());
        }
    }

    TEST_METHOD(IncompleteInstallationFailsDiscovery)
    {
        Assert::ExpectException<std::runtime_error>(
            [] { dh::locate("absent-unreal-fixture", dh::current_host_target()); });
    }

    TEST_METHOD(RejectsSelectionBeforeUsingAnyEngineTools)
    {
        dh::ResolvedStep step{dh::Operation::Package, {dh::Capability::DevelopmentPackage}};
        step.package.scenes.push_back({"harbor", "/Game/Harbor", {}});
        Assert::ExpectException<std::invalid_argument>(
            [&] { dh::execute({}, step, dh::current_host_target(), {}, {}); });
        step.package.scenes.clear();
        step.package.strict = true;
        Assert::ExpectException<std::invalid_argument>(
            [&] { dh::execute({}, step, dh::current_host_target(), {}, {}); });
    }
};
} // namespace tests
