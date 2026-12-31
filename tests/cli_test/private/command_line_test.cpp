#include <CppUnitTest.h>
#include <cli/command_line.hpp>
#include <sstream>
#include <test_support/result_test/assertions.hpp>

namespace dh::cli::tests
{
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

class BufferedOutput : public std::stringbuf
{
  public:
    explicit BufferedOutput(bool reject_flush) : reject_flush(reject_flush)
    {
    }

    int flushes = 0;

  private:
    int sync() override
    {
        ++flushes;
        return reject_flush ? -1 : 0;
    }

    bool reject_flush;
};

TEST_CLASS(CommandLine)
{
  public:
    TEST_METHOD(CheckPassesTypedInputAndPrintsResult)
    {
        application::Commands app;
        app.check = [](const application::DefinitionRequest &request) {
            Assert::IsTrue(request.file.is_absolute());
            Assert::IsTrue(request.file.filename() == std::filesystem::path(u8"\u8239.dh"));
            Assert::AreEqual(std::string("one=two"), request.inputs.at("profile"));
            return Result<application::CheckReport>::success();
        };
        std::ostringstream out;
        std::ostringstream error;
        std::string args[]{"darkhephy", "check", "--file", "\xe8\x88\xb9.dh", "--input", "profile=one=two"};
        Assert::AreEqual(0, command_line(args, app, out, error));
        Assert::AreEqual(std::string("Definition valid\n"), out.str());
        Assert::IsTrue(error.str().empty());
    }

    TEST_METHOD(InvalidOptionsPrecedeApplicationCalls)
    {
        application::Commands app;
        std::ostringstream out;
        std::ostringstream error;
        std::string args[]{"darkhephy", "plan", "--json", "--input", "bad"};
        Assert::AreEqual(2, command_line(args, app, out, error));
        Assert::IsTrue(out.str().empty());
        Assert::AreEqual(std::string("Expected workflow name\n"), error.str());
    }

    TEST_METHOD(InitAndUgsConfigUseIndependentTypedRequests)
    {
        application::Commands app;
        app.init = [](const application::InitRequest &request) {
            Assert::IsTrue(request.project == "Game.uproject");
            return Result<std::filesystem::path>::success("Build.dh");
        };
        app.ugs_config =
            [](const application::UgsConfigRequest &request) -> Result<std::optional<std::string>> {
            Assert::IsTrue(request.depot_project == "//Depot/Game.uproject" && request.modern);
            return Result<std::optional<std::string>>::success("[Archives]\r\n");
        };
        std::ostringstream out;
        std::ostringstream error;
        std::string init[]{"darkhephy", "init", "--project", "Game.uproject"};
        Assert::AreEqual(0, command_line(init, app, out, error));
        Assert::AreEqual(std::string("\"Build.dh\"\n"), out.str());
        out.str({});

        std::string ugs[]{"darkhephy",        "ugs-config",       "--depot-project", "//Depot/Game.uproject",
                          "--editor-archive", "//Depot/Game.zip", "--modern"};
        Assert::AreEqual(0, command_line(ugs, app, out, error));
        Assert::AreEqual(std::string("[Archives]\r\n"), out.str());
        Assert::IsTrue(error.str().empty());
    }

    TEST_METHOD(ChecksOutputCompletionForStandaloneCommands)
    {
        for (const std::string option : {"--version", "--help"})
        {
            const std::string args[]{"darkhephy", option};
            BufferedOutput accepted(false);
            std::ostream durable(&accepted);
            std::ostringstream diagnostics;
            Assert::AreEqual(0, command_line(args, {}, durable, diagnostics));
            Assert::IsTrue(accepted.flushes > 0 && accepted.str().starts_with("darkhephy "));
            Assert::IsTrue(diagnostics.str().empty());

            BufferedOutput rejected(true);
            std::ostream buffered(&rejected);
            Assert::AreEqual(3, command_line(args, {}, buffered, diagnostics));
            Assert::IsTrue(rejected.flushes > 0 && buffered.bad());
            Assert::AreEqual(std::string("Cannot write command output\n"), diagnostics.str());
        }
    }

    TEST_METHOD(ChecksOutputForCommandsWithApplicationReports)
    {
        application::Commands app;
        app.check = [](const application::DefinitionRequest &) {
            return Result<application::CheckReport>::success();
        };
        const std::string args[]{"darkhephy", "check"};
        BufferedOutput rejected(true);
        std::ostream buffered(&rejected);
        std::ostringstream diagnostics;
        Assert::AreEqual(3, command_line(args, app, buffered, diagnostics));
        Assert::AreEqual(std::string("Definition valid\n"), rejected.str());
        Assert::AreEqual(std::string("Cannot write command output\n"), diagnostics.str());

        struct Unwritable : std::streambuf
        {
        } unwritable;

        std::ostream out(&unwritable);
        diagnostics.str({});
        Assert::AreEqual(3, command_line(args, app, out, diagnostics));
        Assert::AreEqual(std::string("Cannot write command output\n"), diagnostics.str());
    }

    TEST_METHOD(FlushesDiagnosticsAndPreservesTheFirstCommandError)
    {
        std::ostringstream out;
        BufferedOutput rejected(true);
        std::ostream diagnostics(&rejected);
        const std::string invalid[]{"darkhephy", "help"};
        Assert::AreEqual(2, command_line(invalid, {}, out, diagnostics));
        Assert::IsTrue(rejected.flushes > 0 && diagnostics.bad());
        Assert::AreEqual(std::string("Unknown command. Run darkhephy --help\n"), rejected.str());

        application::Commands app;
        app.run = [](const application::RunCommand &request) {
            dh::testing::expect_value(request.report.notice(application::RunNotice::EnvironmentBlocked));
            return Result<application::Outcome>::success(application::Outcome::Blocked);
        };
        BufferedOutput deferred(true);
        std::ostream run_diagnostics(&deferred);
        const std::string run[]{"darkhephy", "run", "qa"};
        Assert::AreEqual(3, command_line(run, app, out, run_diagnostics));
        Assert::IsTrue(deferred.flushes > 0 && run_diagnostics.bad());
    }

    TEST_METHOD(StandaloneCommandsAndUnknownAlias)
    {
        application::Commands app;
        std::ostringstream out;
        std::ostringstream error;
        std::string help[]{"darkhephy", "--help"};
        Assert::AreEqual(0, command_line(help, app, out, error));
        Assert::IsTrue(out.str().starts_with("darkhephy init"));
        out.str({});

        std::string version[]{"darkhephy", "--version"};
        Assert::AreEqual(0, command_line(version, app, out, error));
        Assert::IsTrue(out.str().starts_with("darkhephy "));
        out.str({});

        std::string alias[]{"darkhephy", "help"};
        Assert::AreEqual(2, command_line(alias, app, out, error));
        Assert::AreEqual(std::string("Unknown command. Run darkhephy --help\n"), error.str());
        Assert::IsTrue(out.str().empty());
    }

    TEST_METHOD(DoctorAndPlanUseTypedApplicationErrors)
    {
        application::Commands app;
        app.doctor =
            [](const application::WorkflowCommand &request) -> Result<application::DoctorPresentation> {
            Assert::IsTrue(request.workflow.workflow.empty());
            Assert::IsTrue(request.engine == "UE");
            return Result<application::DoctorPresentation>::failure(
                {ErrorCode::Unavailable, "engine unavailable"});
        };
        app.plan =
            [](const application::WorkflowCommand &request) -> Result<application::WorkflowPresentation> {
            Assert::IsTrue(request.workflow.workflow == "qa" && request.detailed_environment);
            return Result<application::WorkflowPresentation>::failure({ErrorCode::InvalidInput, "bad plan"});
        };
        std::ostringstream out;
        std::ostringstream error;
        std::string doctor[]{"darkhephy", "doctor", "--engine", "UE"};
        Assert::AreEqual(3, command_line(doctor, app, out, error));
        Assert::AreEqual(std::string("engine unavailable\n"), error.str());
        error.str({});

        std::string plan[]{"darkhephy", "plan", "qa", "--json"};
        Assert::AreEqual(2, command_line(plan, app, out, error));
        Assert::AreEqual(std::string("bad plan\n"), error.str());
        Assert::IsTrue(out.str().empty());
    }

    TEST_METHOD(RunRendersMachineRecoveryEvidenceWithItsExitCode)
    {
        application::Commands app;
        app.run = [](const application::RunCommand &request) {
            dh::testing::expect_value(request.report.machine_recovery(
                {provisioning::MachineInstallOutcome::RestartRequired, 3010, "Restart the worker"}));
            return Result<application::Outcome>::success(application::Outcome::RestartRequired);
        };
        std::ostringstream out;
        std::ostringstream error;
        const std::string args[]{"darkhephy", "run", "qa"};
        Assert::AreEqual(4, command_line(args, app, out, error));
        Assert::AreEqual(
            std::string(
                "{\"action\":\"managed_machine_recovery\",\"scope\":\"machine\","
                "\"outcome\":\"restart_required\",\"exit_code\":3010,\"reason\":\"Restart the worker\"}\n"),
            out.str());
        Assert::IsTrue(error.str().empty());
    }

    TEST_METHOD(PreservesRestartExitWhenRecoveryReportFlushFails)
    {
        application::Commands app;
        app.run = [](const application::RunCommand &request) {
            dh::testing::expect_value(request.report.machine_recovery(
                {provisioning::MachineInstallOutcome::RestartRequired, 3010, "Restart the worker"}));
            return Result<application::Outcome>::success(application::Outcome::RestartRequired);
        };

        BufferedOutput rejected(true);
        std::ostream out(&rejected);
        std::ostringstream diagnostics;
        const std::string args[]{"darkhephy", "run", "qa", "--managed-setup-only"};
        Assert::AreEqual(4, command_line(args, app, out, diagnostics));
        Assert::IsTrue(rejected.flushes > 0 && out.bad());
        Assert::AreEqual(std::string("Cannot write command output\n"), diagnostics.str());
    }

    TEST_METHOD(RunMapsTypedOutcome)
    {
        application::Commands app;
        app.run = [](const application::RunCommand &request) {
            Assert::IsTrue(request.setup_only);
            Assert::IsTrue(request.workflow.workflow == "qa");
            dh::testing::expect_value(request.report.notice(application::RunNotice::EnvironmentBlocked));
            dh::testing::expect_value(request.report.verify_retained_bundle(Operation::Build));
            return Result<application::Outcome>::success(application::Outcome::RestartRequired);
        };
        std::ostringstream out;
        std::ostringstream error;
        std::string args[]{"darkhephy", "run", "qa", "--managed-setup-only"};
        Assert::AreEqual(4, command_line(args, app, out, error));
        Assert::AreEqual(std::string("build -> verify retained UGS Editor bundle\n"), out.str());
        Assert::AreEqual(std::string("The workflow environment is not ready for execution\n"), error.str());
    }
};
} // namespace dh::cli::tests
