#include "darkhephy/application/application.hpp"
#include <CppUnitTest.h>
#include <stdexcept>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace dh::application::tests
{
namespace
{
constexpr Capability capabilities[]{Capability::AssetValidation};
constexpr EngineAdapter engine{.provider = "unreal", .capabilities = capabilities};
constexpr auto valid_definition = "format 2\nengine unreal { project = \"Game.uproject\" }\n"
                                  "pipeline build_drop { validate }\n";

struct Fixture
{
    std::string definition = valid_definition;
    std::vector<std::string> calls;
    const WorkflowRequest request{{"Build.dh", {}}, "build_drop"};
    Outcome worker = Outcome::Complete;
    Outcome project = Outcome::Complete;
    WorkflowPorts ports{.definition = {[this](const auto &) {
                                           calls.emplace_back("read");
                                           return definition;
                                       },
                                       {},
                                       [](const auto &, const auto &) {}},
                        .host = HostTarget::Windows,
                        .policy = {},
                        .adapters = std::span(&engine, 1),
                        .authorize_publication =
                            [this](const auto &, const auto *, PublicationUse use) {
                                calls.emplace_back(use == PublicationUse::Run ? "authorize run"
                                                                              : "authorize preview");
                            },
                        .observe_workflow =
                            [this](const auto &, WorkflowUse) {
                                calls.emplace_back("observe");
                                return WorkflowPlanning{engine, {}, {}};
                            },
                        .inspect_project =
                            [this](const auto &) {
                                calls.emplace_back("inspect project");
                                return ProjectReport{"Game.uproject", {}, project};
                            }};
    ExecutionPort execution{[this] {
                                calls.emplace_back("worker");
                                return worker;
                            },
                            [this](const auto &, const auto &, ExecutionMode mode) {
                                calls.emplace_back(mode == ExecutionMode::ManagedSetup ? "managed"
                                                                                       : "execute");
                                return Outcome::Complete;
                            }};

    void expect(std::vector<std::string> expected)
    {
        Assert::IsTrue(calls == expected);
    }
};
} // namespace

TEST_CLASS(ApplicationCommands)
{
  public:
    TEST_METHOD(InitCreatesDefinitionAndStopsAtExistingOutput)
    {
        bool exists = false;
        int writes = 0;
        const InitFiles files{
            [&](const auto &) { return exists; }, [](const auto &) { return fs::path("Game.uproject"); },
            [](const auto &) { return true; }, [](const auto &path, const auto &) { return path; },
            [&](const auto &, std::string_view text) {
                ++writes;
                Assert::IsTrue(text.find("Game.uproject") != std::string_view::npos);
                return OutputWrite::Complete;
            }};
        const InitRequest request{"Build.dh", {}};
        Assert::IsTrue(init(request, files) == request.file);
        exists = true;
        Assert::ExpectException<std::invalid_argument>([&] { init(request, files); });
        Assert::AreEqual(1, writes);
    }

    TEST_METHOD(CheckAuthorizesAfterBindingAndStopsOnMalformedInput)
    {
        Fixture fixture;
        Assert::IsTrue(check(fixture.request.definition, fixture.ports).content_policies.empty());
        fixture.expect({"read", "authorize preview"});
        fixture.calls.clear();
        fixture.definition = "invalid";
        Assert::ExpectException<std::invalid_argument>(
            [&] { check(fixture.request.definition, fixture.ports); });
        fixture.expect({"read"});
    }

    TEST_METHOD(DoctorReturnsBlockedProjectAndSkipsInspectionForMalformedInput)
    {
        Fixture fixture;
        const WorkflowRequest request{fixture.request.definition, {}};
        Assert::IsTrue(std::get<ProjectReport>(doctor(request, fixture.ports)).outcome == Outcome::Complete);
        fixture.expect({"read", "inspect project"});
        fixture.calls.clear();
        fixture.project = Outcome::Blocked;
        Assert::IsTrue(std::get<ProjectReport>(doctor(request, fixture.ports)).outcome == Outcome::Blocked);
        fixture.expect({"read", "inspect project"});
        fixture.calls.clear();
        fixture.definition = "invalid";
        Assert::ExpectException<std::invalid_argument>([&] { doctor(request, fixture.ports); });
        fixture.expect({"read"});
    }

    TEST_METHOD(PlanUsesObservationsAndAuthorizesOnlyAfterResolution)
    {
        Fixture fixture;
        const auto report = plan(fixture.request, fixture.ports);
        Assert::IsTrue(report.plan.workflow() == "build_drop");
        fixture.expect({"read", "observe", "authorize preview"});
        fixture.calls.clear();
        const WorkflowRequest missing{fixture.request.definition, "Missing"};
        Assert::ExpectException<std::invalid_argument>([&] { plan(missing, fixture.ports); });
        fixture.expect({"read", "observe"});
    }

    TEST_METHOD(RunAuthorizesBeforeExecutionAndStopsForBlockedWorker)
    {
        Fixture fixture;
        Assert::IsTrue(run(fixture.request, false, fixture.ports, fixture.execution) == Outcome::Complete);
        fixture.expect({"read", "observe", "worker", "authorize run", "execute"});
        fixture.calls.clear();
        fixture.worker = Outcome::Blocked;
        Assert::IsTrue(run(fixture.request, false, fixture.ports, fixture.execution) == Outcome::Blocked);
        fixture.expect({"read", "observe", "worker"});
    }

    TEST_METHOD(ManagedRunUsesItsOwnExecutionBoundary)
    {
        Fixture fixture;
        Assert::IsTrue(run(fixture.request, true, fixture.ports, fixture.execution) == Outcome::Complete);
        fixture.expect({"read", "observe", "managed"});
    }

    TEST_METHOD(UgsConfigPreviewsWithoutWritingAndRefusesConflictingOutput)
    {
        int creates = 0;
        const UgsConfigPorts ports{[](const auto &) { return "existing"; },
                                   [](std::string_view, const auto &) { return "proposed"; },
                                   [](const auto &) { return true; },
                                   [&](const auto &, std::string_view) {
                                       ++creates;
                                       return OutputWrite::CannotCreate;
                                   }};
        UgsConfigRequest request{{}, {}, "//depot/project", "//depot/archive.zip", false};
        Assert::IsTrue(ugs_config(request, ports) == "proposed");
        Assert::AreEqual(0, creates);
        request.output = "UnrealGameSync.ini";
        Assert::ExpectException<std::runtime_error>([&] { ugs_config(request, ports); });
        Assert::AreEqual(1, creates);
    }
};
} // namespace dh::application::tests
