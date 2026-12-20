#include "darkhephy/unreal/unreal.hpp"
#include <CppUnitTest.h>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
TEST_CLASS(UnrealOperationTests)
{
  public:
    TEST_METHOD(LowersUnrealPackagingDeterministicallyWithoutWriting)
    {
        namespace fs = std::filesystem;
        using namespace dh::engine;
        const fs::path project = "fixtures/Harbor Game.uproject";
        const fs::path output = "app01-uncreated-package";
        const auto host = dh::HostTarget::Windows;
        const dh::UnrealOperationPorts adapter({{}, "dotnet", "AutomationTool.dll", "engine"});
        auto probe = adapter.probe({{}, host});
        BoundOperation bound{dh::Operation::Package};
        const LowerRequest request{probe, bound, host, project, output};
        const auto ordinary = adapter.lower(request);
        Assert::IsTrue(ordinary.status == Status::Ready);
        Assert::IsTrue(ordinary.work == adapter.lower(request).work);
        const auto &invocation = std::get<Invocation>(ordinary.work.front());
        Assert::IsTrue(invocation.executable == "dotnet");
        Assert::IsTrue(invocation.arguments.front() == "AutomationTool.dll");
        Assert::IsTrue(ordinary.writable.front() == output);

        bound.package.strict = true;
        Assert::IsTrue(adapter.lower(request).status == Status::Unsupported);
        static constexpr dh::Capability selected[]{
            dh::Capability::Packaging, dh::Capability::PackageSceneSelection, dh::Capability::StrictPackage};
        probe.adapter.capabilities = selected;
        const auto strict = adapter.lower(request);
        Assert::IsTrue(strict.status == Status::Ready);
        Assert::IsTrue(std::get<Action>(strict.work.front()) == Action::PackageSelected);
        Assert::IsTrue(strict.expected == EvidenceKind::StrictPackage);
        Assert::IsFalse(fs::exists(output));
    }
};
} // namespace tests
