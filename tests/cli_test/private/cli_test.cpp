#include "darkhephy/cli/command_line.hpp"
#include <CppUnitTest.h>
#include <sstream>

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
            return application::CheckReport{};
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
            return std::filesystem::path("Build.dh");
        };
        app.ugs_config = [](const application::UgsConfigRequest &request) -> std::optional<std::string> {
            Assert::IsTrue(request.depot_project == "//Depot/Game.uproject" && request.modern);
            return "[Archives]\r\n";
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
        app.doctor = [](const application::WorkflowCommand &request) -> application::DoctorPresentation {
            Assert::IsTrue(request.workflow.workflow.empty());
            Assert::IsTrue(request.engine == "UE");
            throw std::runtime_error("engine unavailable");
        };
        app.plan = [](const application::WorkflowCommand &request) -> application::WorkflowPresentation {
            Assert::IsTrue(request.workflow.workflow == "qa" && request.detailed_environment);
            throw std::invalid_argument("bad plan");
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

    TEST_METHOD(RunMapsTypedOutcome)
    {
        application::Commands app;
        app.run = [](const application::RunCommand &request) {
            Assert::IsTrue(request.setup_only);
            Assert::IsTrue(request.workflow.workflow == "qa");
            request.report.notice(application::RunNotice::EnvironmentBlocked);
            request.report.verify_retained_bundle(Operation::Build);
            return application::Outcome::RestartRequired;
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
