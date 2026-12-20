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
        const std::vector<std::string> arguments{"AutomationTool.dll",
                                                 "BuildCookRun",
                                                 "-project=fixtures/Harbor Game.uproject",
                                                 "-platform=Win64",
                                                 "-clientconfig=Development",
                                                 "-build",
                                                 "-cook",
                                                 "-stage",
                                                 "-pak",
                                                 "-package",
                                                 "-unattended",
                                                 "-nop4",
                                                 "-archive",
                                                 "-archivedirectory=app01-uncreated-package"};
        Assert::IsTrue(invocation.arguments == arguments);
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

    TEST_METHOD(LowersExactEditorCommandsWithoutWriting)
    {
        namespace fs = std::filesystem;
        using namespace dh::engine;
        const fs::path project = "Harbor Game.uproject";
        const fs::path output = "editor-test-output";
        const auto host = dh::HostTarget::Windows;
        const dh::UnrealOperationPorts adapter(
            {"UnrealEditor-Cmd.exe", "dotnet", "AutomationTool.dll", "engine"});
        const auto probe = adapter.probe({{}, host});
        BoundOperation bound{dh::Operation::Test};
        const LowerRequest request{probe, bound, host, project, output};
        const auto smoke = adapter.lower(request);
        const auto &smoke_command = std::get<Invocation>(smoke.work.front());
        const std::vector<std::string> smoke_arguments{"Harbor Game.uproject",
                                                       "-ExecCmds=Automation RunFilter Smoke; Quit",
                                                       "-ReportExportPath=editor-test-output",
                                                       "-abslog=" + (output / "automation.log").string(),
                                                       "-unattended",
                                                       "-nop4",
                                                       "-NullRHI",
                                                       "-nosplash"};
        Assert::IsTrue(smoke_command.executable == "UnrealEditor-Cmd.exe");
        Assert::IsTrue(smoke_command.arguments == smoke_arguments);
        Assert::IsTrue(smoke.expected == EvidenceKind::Smoke);

        bound.operation = dh::Operation::Validate;
        const auto validation = adapter.lower(request);
        const auto &validation_command = std::get<Invocation>(validation.work.front());
        const std::vector<std::string> validation_arguments{
            "Harbor Game.uproject", "-run=DataValidation", "-unattended", "-nop4", "-NullRHI", "-stdout"};
        Assert::IsTrue(validation_command.arguments == validation_arguments);
        Assert::IsTrue(validation.expected == EvidenceKind::ToolCompletion);
        Assert::IsFalse(fs::exists(output));
    }
};
} // namespace tests
