#include "synthetic_engine.hpp"
#include <CppUnitTest.h>
#include <application/workflow_use_cases.hpp>
#include <chrono>
#include <fstream>
#include <result/throwing_boundary.hpp>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace dh::conformance
{
namespace
{
namespace fs = std::filesystem;
using application::Outcome;
using engine::EvidenceKind;
using engine::Status;

std::string read(const fs::path &path)
{
    std::ifstream stream(path);
    return {std::istreambuf_iterator<char>(stream), {}};
}

std::string definition_text()
{
    const auto root = fs::path(__FILE__).parent_path().parent_path().parent_path().parent_path();
    auto source = read(root / "fixtures/engine-conformance/Build.dh");
    const std::string_view unreal =
        R"(engine unreal { project = "Native & Project/Harbor.uproject" scenes = { harbor = "/Game/Maps/Harbor" } })";
    const auto resource = source.find(unreal);
    Assert::IsTrue(resource != std::string::npos);
    source.replace(
        resource, unreal.size(),
        R"(engine synthetic { project = "project/Quartz.synthetic" scenes = { harbor = "quartz:harbor" } })");
    return source;
}

struct Scratch
{
    fs::path root =
        fs::temp_directory_path() /
        ("darkhephy-qa02-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

    Scratch()
    {
        Assert::IsTrue(fs::create_directory(root));
    }

    ~Scratch()
    {
        std::error_code ignored;
        fs::remove_all(root, ignored);
    }
};

struct Fixture
{
    Scratch scratch;
    fs::path project = scratch.root / "project/Quartz.synthetic";
    fs::path installation = scratch.root / "toolchain";
    fs::path output = scratch.root / "run";
    SyntheticEngine adapter;
    const EngineAdapter catalog[1]{adapter.describe()};
    application::WorkflowRequest request{{scratch.root / "Build.dh", {{"flavor", "development"}}}, "qa"};
    execution::Result result{};
    engine::ProbeResult observed{};

    explicit Fixture(SmokeFault fault = SmokeFault::None) : adapter(fault)
    {
        fs::create_directory(project.parent_path());
        std::ofstream(project) << "Quartz\n";
        fs::create_directory(installation);
        std::ofstream(installation / "toolchain") << "ready\n";
        std::ofstream(request.definition.file) << definition_text();
    }

    application::WorkflowPorts ports()
    {
        return {{read,
                 {},
                 [&](const Definition &file, const auto &path) {
                     Assert::IsTrue(path.parent_path() / file.engine.project == project);
                 }},
                HostTarget::Windows,
                {},
                catalog,
                [](const auto &, const auto *, auto) {},
                [&](const Definition &file, auto) { return observe(file); },
                {}};
    }

    application::WorkflowPlanning observe(const Definition &file)
    {
        dh::legacy::value_or_throw(
            resolve_adapter(catalog, file.engine.provider, file.engine.provider_source));
        observed = adapter.probe({installation, HostTarget::Windows, true,
                                  request.definition.file.parent_path() / file.engine.project});
        return {observed.adapter,
                {.inspect =
                     [&](const WorkflowEnvironment &selected) {
                         EnvironmentInspection report;
                         for (const auto &blocker : observed.blockers)
                         {
                             if (std::ranges::find(selected.capabilities, blocker.capability) !=
                                 selected.capabilities.end())
                             {
                                 report.checkout_blocker = blocker.diagnostic;
                                 break;
                             }
                         }

                         return report;
                     },
                 .qualify_build =
                     [&](const auto &spec, const auto &) {
                         const auto variant =
                             std::ranges::find(observed.variants, spec, &engine::BuildVariant::specification);
                         Assert::IsTrue(variant != observed.variants.end() && variant->target.has_value());
                         return Result<std::string>::success(*variant->target);
                     }},
                {}};
    }

    Outcome run()
    {
        const application::ExecutionPort run_port{
            [] { return Outcome::Complete; },
            [&](const auto &, const auto &plan, auto mode) {
                Assert::IsTrue(mode == application::ExecutionMode::Workflow);
                if (application::environment_unready(plan.environment()))
                {
                    return Outcome::Blocked;
                }

                result = application::execute_workflow(
                    plan, {.verify_environment = [](const auto &) {},
                           .engine =
                               [&](auto &step) {
                                   const auto &engine = step.run_engine(
                                       observed, project, output / ("step-" + std::to_string(step.index())),
                                       adapter, adapter, [&](const auto &, const auto &work) {
                                           return dh::Result<dh::engine::CompletedOperation>::success(
                                               adapter.perform(work));
                                       });
                                   return engine.native_exit_code;
                               }});
                if (result.failure)
                {
                    std::rethrow_exception(result.failure);
                }

                return result.status == execution::Status::Succeeded ? Outcome::Complete : Outcome::Failed;
            }};
        return application::run(request, false, ports(), run_port);
    }

    void expect_order(std::initializer_list<Operation> expected)
    {
        Assert::AreEqual(expected.size(), result.steps.size());
        Assert::IsTrue(std::ranges::equal(expected, result.steps, {}, std::identity{},
                                          &execution::StepResult::operation));
        for (size_t index = 0; index < expected.size(); ++index)
        {
            Assert::AreEqual(index + 1, result.steps[index].index);
        }
    }
};

void expect_smoke(const execution::StepResult &step)
{
    const auto &result = step.engine.value();
    Assert::IsTrue(result.status == Status::Ready && result.expected == EvidenceKind::Smoke);
    const auto &smoke = std::get<engine::SmokeEvidence>(result.evidence);
    Assert::IsTrue(smoke.outcome == engine::SmokeOutcome::Passed);
    Assert::AreEqual(1u, smoke.count);
    Assert::IsTrue(read(smoke.report) == "Quartz.Boot pass\n");
    Assert::IsTrue(read(smoke.log) == "completed 1\n");
}

void check_smoke_failure(SmokeFault fault, Status expected, int native_exit = 0)
{
    Fixture fixture(fault);
    Assert::IsTrue(fixture.run() == Outcome::Failed);
    fixture.expect_order({Operation::Validate, Operation::Test});
    const auto &failed = fixture.result.steps.back().engine.value();
    Assert::IsTrue(failed.expected == EvidenceKind::Smoke && failed.status == expected);
    Assert::AreEqual(native_exit, failed.native_exit_code);
    if (fault == SmokeFault::WrongOutput)
    {
        Assert::IsTrue(failed.diagnostic.find("does not belong to the current operation output") !=
                       std::string::npos);
    }

    Assert::IsTrue(std::holds_alternative<std::monostate>(failed.evidence));
    Assert::IsFalse(fs::exists(fixture.output / "step-3"));
    Assert::AreEqual(size_t{native_exit ? 5u : 6u}, fixture.adapter.events.size());
}
} // namespace

TEST_CLASS(SyntheticEngineConformance)
{
  public:
    TEST_METHOD(PortablePipelineProducesOrderedEvidence)
    {
        Fixture fixture;
        application::check(fixture.request.definition, fixture.ports());
        const auto planned = application::plan(fixture.request, fixture.ports());
        Assert::IsTrue(planned.outcome == Outcome::Complete);
        Assert::IsTrue(planned.plan.engine().provider == "synthetic");
        const auto &build = planned.plan.steps().at(2).build.value();
        Assert::IsTrue(build.target == "QuartzPlayer");
        Assert::IsTrue(build.specification.configuration == build::BuildConfiguration::Development);
        Assert::IsTrue(build.specification.role == build::BuildRole::Game);
        Assert::IsTrue(fixture.observed.identity.build_id == "synthetic-v1");
        Assert::IsTrue(fixture.adapter.events.empty() && !fs::exists(fixture.output));

        Assert::IsTrue(fixture.run() == Outcome::Complete);
        fixture.expect_order({Operation::Validate, Operation::Test, Operation::Package});
        Assert::IsTrue(read(fixture.output / "step-1/validation.txt") == "validated Quartz\n");
        expect_smoke(fixture.result.steps[1]);
        const auto &package = std::get<engine::PackageEvidence>(fixture.result.steps[2].engine->evidence);
        Assert::IsFalse(package.inventory_verified);
        Assert::IsTrue(read(package.archive) == "QuartzPlayer development\n");
        const std::vector<std::string> expected{"lower validate", "run validate", "collect validation",
                                                "lower test",     "run test",     "collect smoke",
                                                "lower package",  "run package",  "collect package"};
        Assert::IsTrue(fixture.adapter.events == expected);
    }

    TEST_METHOD(CompileAndPreflightUseTheQualifiedSyntheticTargets)
    {
        Fixture compile;
        compile.request.workflow = "compile";
        Assert::IsTrue(compile.run() == Outcome::Complete);
        compile.expect_order({Operation::Build});
        const auto &game = std::get<engine::BuildEvidence>(compile.result.steps.front().engine->evidence);
        Assert::IsTrue(read(game.receipt) == "QuartzPlayer development\n");

        Fixture preflight;
        preflight.request.workflow = "preflight";
        Assert::IsTrue(preflight.run() == Outcome::Complete);
        preflight.expect_order({Operation::BuildEditor, Operation::Validate, Operation::Test});
        const auto &editor = std::get<engine::BuildEvidence>(preflight.result.steps.front().engine->evidence);
        Assert::IsTrue(read(editor.receipt) == "QuartzWorkbench development\n");
        expect_smoke(preflight.result.steps.back());
    }

    TEST_METHOD(StrictCapabilityIsRejectedBeforeExecution)
    {
        Fixture fixture;
        fixture.request.workflow = "strict_qa";
        try
        {
            fixture.run();
            Assert::Fail(L"Expected strict package rejection");
        }
        catch (const std::invalid_argument &error)
        {
            Assert::IsTrue(std::string_view(error.what()).find("missing capability strict_package") !=
                           std::string_view::npos);
        }

        Assert::IsTrue(fixture.adapter.events.empty() && !fs::exists(fixture.output));
    }

    TEST_METHOD(MissingToolchainBlocksDoctorAndRunBeforeExecution)
    {
        Fixture fixture;
        fs::remove(fixture.installation / "toolchain");
        const auto report =
            std::get<application::WorkflowReport>(application::doctor(fixture.request, fixture.ports()));
        Assert::IsTrue(report.outcome == Outcome::Blocked);
        Assert::IsTrue(fixture.observed.eligibility(Capability::AutomationTests) == Status::Blocked);
        Assert::IsTrue(fixture.run() == Outcome::Blocked);
        Assert::IsTrue(fixture.adapter.events.empty() && !fs::exists(fixture.output));
    }

    TEST_METHOD(NativeFailureSkipsCollectionAndStopsPackage)
    {
        check_smoke_failure(SmokeFault::NativeFailure, Status::ExecutionFailed, 47);
    }

    TEST_METHOD(AbsentMalformedIncompleteAndFailedSmokeStopPackage)
    {
        for (const auto fault : {SmokeFault::MissingReport, SmokeFault::InvalidReport, SmokeFault::Incomplete,
                                 SmokeFault::Failed})
        {
            check_smoke_failure(fault, Status::EvidenceUnavailable);
        }
    }

    TEST_METHOD(ExecutionRejectsVerifiedSmokeFromAnotherOutput)
    {
        check_smoke_failure(SmokeFault::WrongOutput, Status::EvidenceUnavailable);
    }
};
} // namespace dh::conformance
