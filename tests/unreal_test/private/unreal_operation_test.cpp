#include "darkhephy/unreal/unreal.hpp"
#include "src/unreal/private/unreal_detail.hpp"
#include <CppUnitTest.h>
#include <chrono>
#include <fstream>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
namespace
{
namespace fs = std::filesystem;
constexpr auto smoke_log =
    "[2026.12.10-20.52.41:471][158]LogAutomationCommandLine: Display: Running 2 Automation Tests\r\n";
constexpr auto smoke_report = R"({"succeeded":0,"succeededWithWarnings":1,"failed":0,"notRun":0,"inProcess":0,
    "tests":[{"fullTestPath":"Harbor.Channel","state":"Success","errors":0,"warnings":1},
             {"fullTestPath":"Harbor.MultiDevice","state":"Skipped","errors":0,"warnings":1}]})";

struct SmokeFiles
{
    fs::path root =
        fs::temp_directory_path() /
        ("dh-smoke-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

    SmokeFiles()
    {
        fs::create_directory(root);
        std::ofstream(root / "automation.log", std::ios::binary) << smoke_log;
    }

    ~SmokeFiles()
    {
        std::error_code ignored;
        fs::remove_all(root, ignored);
    }

    void write_report(std::string_view report) const
    {
        std::ofstream(root / "index.json", std::ios::binary) << report;
    }
};
} // namespace

TEST_CLASS(UnrealOperationTests)
{
  public:
    TEST_METHOD(CountsWarningSuccessAndExcludesSkippedTests)
    {
        using namespace dh::engine;
        const SmokeFiles files;
        files.write_report(std::string("\xef\xbb\xbf") + smoke_report);
        const auto completed = dh::unreal_detail::read_smoke_evidence(0, files.root);
        Assert::IsTrue(completed.diagnostic.empty());
        const auto result = collect_evidence(EvidenceKind::Smoke, completed);
        Assert::IsTrue(result.status == Status::Ready);
        const auto &smoke = std::get<SmokeEvidence>(result.product);
        Assert::IsTrue(smoke.count == 1 && smoke.outcome == SmokeOutcome::Passed);
        Assert::IsTrue(smoke.report == files.root / "index.json" &&
                       smoke.log == files.root / "automation.log");

        const auto failed = dh::unreal_detail::read_smoke_evidence(47, files.root);
        Assert::IsTrue(collect_evidence(EvidenceKind::Smoke, failed).status == Status::ExecutionFailed);
    }

    TEST_METHOD(RejectsContradictoryAndInvalidAutomationReports)
    {
        using namespace dh::engine;
        const SmokeFiles files;
        const auto expect_invalid = [&](std::string_view report) {
            files.write_report(report);
            const auto completed = dh::unreal_detail::read_smoke_evidence(0, files.root);
            Assert::IsTrue(collect_evidence(EvidenceKind::Smoke, completed).status ==
                           Status::EvidenceUnavailable);
            Assert::IsFalse(completed.diagnostic.empty());
        };

        expect_invalid("");
        expect_invalid(R"({"succeeded":1,"tests":[)");
        auto report = std::string(smoke_report);
        report.replace(report.find("Harbor.MultiDevice"), std::string_view("Harbor.MultiDevice").size(),
                       "Harbor.Channel");
        expect_invalid(report);
        report = smoke_report;
        report.replace(report.find("Success"), std::string_view("Success").size(), "Skipped");
        expect_invalid(report);
        report = smoke_report;
        report.replace(report.find("\"warnings\":1"), std::string_view("\"warnings\":1").size(),
                       "\"warnings\":0");
        expect_invalid(report);
    }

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
