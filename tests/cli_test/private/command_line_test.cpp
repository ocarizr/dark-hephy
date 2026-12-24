#include <CppUnitTest.h>
#include <cli/command_line.hpp>
#include <sstream>
#include <test_support/result_test/assertions.hpp>

namespace dh::cli::tests
{
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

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
