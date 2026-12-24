#include <CppUnitTest.h>
#include <application/workflow_use_cases.hpp>
#include <test_support/result_test/assertions.hpp>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace dh::application::tests
{
using dh::testing::expect_failure;
using dh::testing::expect_value;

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
    WorkflowPorts ports{
        .definition = {[this](const auto &) {
                           calls.emplace_back("read");
                           return Result<std::string>::success(definition);
                       },
                       {},
                       [](const auto &, const auto &) { return Result<void>::success(); }},
        .host = HostTarget::Windows,
        .policy = {},
        .adapters = std::span(&engine, 1),
        .authorize_publication =
            [this](const auto &, const auto *, PublicationUse use) {
                calls.emplace_back(use == PublicationUse::Run ? "authorize run" : "authorize preview");
                return Result<void>::success();
            },
        .observe_workflow =
            [this](const auto &, WorkflowUse) {
                calls.emplace_back("observe");
                return Result<WorkflowPlanning>::success(WorkflowPlanning{engine, {}, {}});
            },
        .inspect_project =
            [this](const auto &) {
                calls.emplace_back("inspect project");
                return Result<ProjectReport>::success(ProjectReport{"Game.uproject", {}, project});
            }};
    ExecutionPort execution{[this] {
                                calls.emplace_back("worker");
                                return Result<Outcome>::success(worker);
                            },
                            [this](const auto &, const auto &, ExecutionMode mode) {
                                calls.emplace_back(mode == ExecutionMode::ManagedSetup ? "managed"
                                                                                       : "execute");
                                return Result<Outcome>::success(Outcome::Complete);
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
        const InitFiles files{[&](const auto &) { return Result<bool>::success(exists); },
                              [](const auto &) { return Result<fs::path>::success("Game.uproject"); },
                              [](const auto &) { return Result<bool>::success(true); },
                              [](const auto &path, const auto &) { return Result<fs::path>::success(path); },
                              [&](const auto &, std::string_view text) {
                                  ++writes;
                                  Assert::IsTrue(text.find("Game.uproject") != std::string_view::npos);
                                  return Result<OutputWrite>::success(OutputWrite::Complete);
                              }};
        const InitRequest request{"Build.dh", {}};
        Assert::IsTrue(expect_value(init(request, files)) == request.file);
        exists = true;
        expect_failure(init(request, files));
        Assert::AreEqual(1, writes);
    }

    TEST_METHOD(CheckAuthorizesAfterBindingAndStopsOnMalformedInput)
    {
        Fixture fixture;
        Assert::IsTrue(
            expect_value(check(fixture.request.definition, fixture.ports)).content_policies.empty());
        fixture.expect({"read", "authorize preview"});
        fixture.calls.clear();
        fixture.definition = "invalid";
        expect_failure(check(fixture.request.definition, fixture.ports));
        fixture.expect({"read"});
    }

    TEST_METHOD(DoctorReturnsBlockedProjectAndSkipsInspectionForMalformedInput)
    {
        Fixture fixture;
        const WorkflowRequest request{fixture.request.definition, {}};
        Assert::IsTrue(std::get<ProjectReport>(expect_value(doctor(request, fixture.ports))).outcome ==
                       Outcome::Complete);
        fixture.expect({"read", "inspect project"});
        fixture.calls.clear();
        fixture.project = Outcome::Blocked;
        Assert::IsTrue(std::get<ProjectReport>(expect_value(doctor(request, fixture.ports))).outcome ==
                       Outcome::Blocked);
        fixture.expect({"read", "inspect project"});
        fixture.calls.clear();
        fixture.definition = "invalid";
        expect_failure(doctor(request, fixture.ports));
        fixture.expect({"read"});
    }

    TEST_METHOD(PlanUsesObservationsAndAuthorizesOnlyAfterResolution)
    {
        Fixture fixture;
        const auto report = expect_value(plan(fixture.request, fixture.ports));
        Assert::IsTrue(report.plan.workflow() == "build_drop");
        fixture.expect({"read", "observe", "authorize preview"});
        fixture.calls.clear();
        const WorkflowRequest missing{fixture.request.definition, "Missing"};
        expect_failure(plan(missing, fixture.ports));
        fixture.expect({"read", "observe"});
    }

    TEST_METHOD(RunAuthorizesBeforeExecutionAndStopsForBlockedWorker)
    {
        Fixture fixture;
        Assert::IsTrue(expect_value(run(fixture.request, false, fixture.ports, fixture.execution)) ==
                       Outcome::Complete);
        fixture.expect({"read", "observe", "worker", "authorize run", "execute"});
        fixture.calls.clear();
        fixture.worker = Outcome::Blocked;
        Assert::IsTrue(expect_value(run(fixture.request, false, fixture.ports, fixture.execution)) ==
                       Outcome::Blocked);
        fixture.expect({"read", "observe", "worker"});
    }

    TEST_METHOD(AuthorizationFailureStopsRunBeforeExecution)
    {
        Fixture fixture;
        fixture.ports.authorize_publication = [&](const auto &, const auto *, PublicationUse) {
            fixture.calls.emplace_back("authorize run");
            return Result<void>::failure({ErrorCode::Unavailable, "authorization changed"});
        };
        expect_failure(run(fixture.request, false, fixture.ports, fixture.execution), ErrorCode::Unavailable,
                       "authorization changed");
        fixture.expect({"read", "observe", "worker", "authorize run"});
    }

    TEST_METHOD(ObservationFailureReachesPlanBeforeAuthorization)
    {
        Fixture fixture;
        fixture.ports.observe_workflow = [&](const auto &, WorkflowUse) {
            fixture.calls.emplace_back("observe");
            return Result<WorkflowPlanning>::failure({ErrorCode::IoFailure, "cannot inspect target"});
        };
        expect_failure(plan(fixture.request, fixture.ports), ErrorCode::IoFailure, "cannot inspect target");
        fixture.expect({"read", "observe"});
    }

    TEST_METHOD(ManagedRunUsesItsOwnExecutionBoundary)
    {
        Fixture fixture;
        Assert::IsTrue(expect_value(run(fixture.request, true, fixture.ports, fixture.execution)) ==
                       Outcome::Complete);
        fixture.expect({"read", "observe", "managed"});
    }

    TEST_METHOD(UgsConfigPreviewsWithoutWritingAndRefusesConflictingOutput)
    {
        int creates = 0;
        const UgsConfigPorts ports{
            [](const auto &) { return Result<std::string>::success("existing"); },
            [](std::string_view, const auto &) { return Result<std::string>::success("proposed"); },
            [](const auto &) { return Result<bool>::success(true); },
            [&](const auto &, std::string_view) {
                ++creates;
                return Result<OutputWrite>::success(OutputWrite::CannotCreate);
            }};
        UgsConfigRequest request{{}, {}, "//depot/project", "//depot/archive.zip", false};
        Assert::IsTrue(expect_value(ugs_config(request, ports)) == "proposed");
        Assert::AreEqual(0, creates);
        request.output = "UnrealGameSync.ini";
        expect_failure(ugs_config(request, ports), ErrorCode::IoFailure,
                       "Cannot create the proposed UGS configuration");
        Assert::AreEqual(1, creates);
    }
};
} // namespace dh::application::tests
