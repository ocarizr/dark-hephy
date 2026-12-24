#include <CppUnitTest.h>
#include <execution/step_execution.hpp>
#include <test_support/result_test/assertions.hpp>
#include <workflow/planning.hpp>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace dh::execution
{
namespace
{
class OfflineOperation final : public engine::LowerPort, public engine::CollectPort
{
  public:
    engine::Product substituted;
    engine::EvidenceKind expected = engine::EvidenceKind::StrictPackage;

    dh::Result<engine::LoweredOperation> lower(const engine::LowerRequest &) const override
    {
        return dh::Result<engine::LoweredOperation>::success(engine::LoweredOperation{
            engine::Status::Ready, {engine::Action::PackageSelected}, {}, {}, expected});
    }

    engine::Collection collect(engine::EvidenceKind kind,
                               const engine::CompletedOperation &completed) const override
    {
        if (!std::holds_alternative<std::monostate>(substituted))
        {
            return {engine::Status::Ready, substituted};
        }

        return engine::collect_evidence(kind, completed);
    }
};

ResolvedPlan package_plan()
{
    constexpr Capability capabilities[]{Capability::Packaging};
    const EngineAdapter adapters[]{{"fixture", capabilities}};
    const Definition definition{{"fixture", "Game.uproject"},
                                {{"qa", {{{Operation::Package}, {Operation::Package}}}}}};
    return dh::testing::expect_value(plan(definition, "qa", adapters, HostTarget::Windows));
}
} // namespace

TEST_CLASS(ExecutionTests)
{
  public:
    TEST_METHOD(StopsAfterFirstFailure)
    {
        const auto selected = package_plan();
        std::vector<size_t> steps;
        const StepEffect run = [&](Step &step) {
            steps.push_back(step.index());
            return dh::Result<int>::success(47);
        };
        const auto result = execute(selected, {.engine = run});
        Assert::IsTrue(steps == std::vector<size_t>{1});
        Assert::IsTrue(result.status == Status::Failed);
        Assert::AreEqual(47, result.exit_code);
    }

    TEST_METHOD(PreservesTheFirstTypedFailure)
    {
        const auto selected = package_plan();
        size_t attempts = 0;
        const auto result =
            execute(selected, {.engine = [&](Step &) {
                        ++attempts;
                        return dh::Result<int>::failure({ErrorCode::InvalidInput, "authorization changed"});
                    }});
        Assert::AreEqual(size_t{1}, attempts);
        Assert::IsTrue(result.status == Status::Failed);
        Assert::IsTrue(result.failure.has_value());
        Assert::IsTrue(result.failure->code == ErrorCode::InvalidInput);
        Assert::IsTrue(result.failure->message == "authorization changed");
    }

    TEST_METHOD(PreservesEvidenceWhenAnEffectFailsDuringCancellation)
    {
        const auto selected = package_plan();
        OfflineOperation port;
        bool cancelled = false;
        size_t attempts = 0;
        const auto report = execute(
            selected,
            {.engine =
                 [&](Step &step) {
                     ++attempts;
                     dh::testing::expect_value(
                         step.run_engine({}, {}, "run/1", port, port, [](const auto &request, const auto &) {
                             return dh::Result<engine::CompletedOperation>::success(
                                 engine::CompletedOperation{
                                     0, engine::PackageEvidence{request.output / "package", true}});
                         }));
                     cancelled = true;
                     return dh::Result<int>::failure({ErrorCode::IoFailure, "publication interrupted"});
                 },
             .cancelled = [&] { return cancelled; }});
        Assert::AreEqual(size_t{1}, attempts);
        Assert::AreEqual(size_t{1}, report.steps.size());
        Assert::IsTrue(report.status == Status::Cancelled);
        Assert::IsTrue(report.steps.front().status == Status::Cancelled);
        Assert::IsTrue(report.steps.front().engine.has_value());
        Assert::IsTrue(report.failure.has_value());
        Assert::IsTrue(report.failure->code == ErrorCode::IoFailure);
        Assert::IsTrue(report.failure->message == "publication interrupted");
    }

    TEST_METHOD(StopsBeforeDispatchWhenTheCheckpointFails)
    {
        const auto selected = package_plan();
        size_t attempts = 0;
        const auto report =
            execute(selected, {.before_step =
                                   [] {
                                       return dh::Result<void>::failure(
                                           {ErrorCode::Unavailable, "worker status unavailable"});
                                   },
                               .engine =
                                   [&](Step &) {
                                       ++attempts;
                                       return dh::Result<int>::success(0);
                                   }});
        Assert::AreEqual(size_t{0}, attempts);
        Assert::AreEqual(size_t{1}, report.steps.size());
        Assert::IsTrue(report.status == Status::Failed);
        Assert::IsTrue(report.failure.has_value());
        Assert::IsTrue(report.failure->code == ErrorCode::Unavailable);
        Assert::IsTrue(report.failure->message == "worker status unavailable");
    }

    TEST_METHOD(CancellationBlocksRemainingEffects)
    {
        const auto selected = package_plan();
        bool cancelled = true;
        size_t calls = 0;
        const StepEffect run = [&](Step &) {
            ++calls;
            cancelled = true;
            return dh::Result<int>::success(0);
        };
        const Effects effects{.engine = run, .cancelled = [&] { return cancelled; }};
        Assert::IsTrue(execute(selected, effects).status == Status::Cancelled);
        Assert::AreEqual(size_t{0}, calls);
        cancelled = false;
        Assert::IsTrue(execute(selected, effects).status == Status::Cancelled);
        Assert::AreEqual(size_t{1}, calls);
    }

    TEST_METHOD(RepeatedOperationsKeepEvidenceWithTheirStep)
    {
        const auto selected = package_plan();
        OfflineOperation port;
        const auto effect = [&](Step &step) {
            const auto output = std::filesystem::path("run") / std::to_string(step.index());
            dh::testing::expect_value(
                step.run_engine({}, {}, output, port, port, [](const auto &request, const auto &) {
                    Assert::IsTrue(request.bound.operation == Operation::Package);
                    return dh::Result<engine::CompletedOperation>::success(engine::CompletedOperation{
                        0, engine::PackageEvidence{request.output / "package", true}});
                }));
            return dh::Result<int>::success(0);
        };
        const auto result = execute(selected, {.engine = effect});
        Assert::IsTrue(result.status == Status::Succeeded);
        Assert::IsTrue(result.workflow == "qa" && result.host == HostTarget::Windows);
        Assert::AreEqual(size_t{2}, result.steps.size());
        for (const auto &record : result.steps)
        {
            Assert::IsTrue(record.operation == Operation::Package && record.engine.has_value());
            const auto &package = std::get<engine::PackageEvidence>(record.engine->evidence);
            Assert::IsTrue(package.archive ==
                           std::filesystem::path("run") / std::to_string(record.index) / "package");
        }
    }

    TEST_METHOD(OrdinaryPackageMayUseTheStepOutputAsItsArchive)
    {
        const auto selected = package_plan();
        OfflineOperation port;
        port.expected = engine::EvidenceKind::Package;
        const auto result = execute(
            selected, {.engine = [&](Step &step) {
                const auto output = std::filesystem::path("run") / std::to_string(step.index());
                dh::testing::expect_value(
                    step.run_engine({}, {}, output, port, port, [](const auto &request, const auto &) {
                        return dh::Result<engine::CompletedOperation>::success(
                            engine::CompletedOperation{0, engine::PackageEvidence{request.output, false}});
                    }));
                return dh::Result<int>::success(0);
            }});
        Assert::IsTrue(result.status == Status::Succeeded);
        Assert::AreEqual(size_t{2}, result.steps.size());
    }

    TEST_METHOD(RejectsCountOnlySmokeEvenFromACollectorThatReportsReady)
    {
        constexpr Capability capabilities[]{Capability::AutomationTests, Capability::Packaging};
        const EngineAdapter adapters[]{{"fixture", capabilities}};
        const Definition definition{{"fixture", "Game.uproject"},
                                    {{"qa", {{{Operation::Test}, {Operation::Package}}}}}};
        const auto selected =
            dh::testing::expect_value(plan(definition, "qa", adapters, HostTarget::Windows));
        OfflineOperation port;
        port.expected = engine::EvidenceKind::Smoke;
        port.substituted = engine::SmokeEvidence{"run/1/index.json", "run/1/automation.log", 1};
        const auto result = execute(selected, {.engine = [&](Step &step) {
                                        Assert::IsTrue(step.index() == 1);
                                        dh::testing::expect_value(step.run_engine(
                                            {}, {}, "run/1", port, port, [&](const auto &, const auto &) {
                                                return dh::Result<engine::CompletedOperation>::success(
                                                    engine::CompletedOperation{0, port.substituted});
                                            }));
                                        return dh::Result<int>::success(0);
                                    }});
        Assert::IsTrue(result.status == Status::Failed);
        Assert::AreEqual(1, result.exit_code);
        Assert::IsTrue(result.steps.front().engine->status == engine::Status::EvidenceUnavailable);
        Assert::AreEqual(size_t{1}, result.steps.size());
    }

    TEST_METHOD(RejectsAbsentSubstitutedAndPreviousStepEvidence)
    {
        const auto selected = package_plan();
        OfflineOperation port;
        const engine::Product current = engine::PackageEvidence{"run/1/package", true};
        const auto attempt = [&](const engine::Product &completed, const engine::Product &substituted) {
            port.substituted = substituted;
            return execute(selected, {.engine = [&](Step &step) {
                               const auto output =
                                   std::filesystem::path("run") / std::to_string(step.index());
                               dh::testing::expect_value(step.run_engine(
                                   {}, {}, output, port, port, [&](const auto &, const auto &) {
                                       return dh::Result<engine::CompletedOperation>::success(
                                           engine::CompletedOperation{0, completed});
                                   }));
                               return dh::Result<int>::success(0);
                           }});
        };
        const auto absent = attempt({}, {});
        const auto swapped = attempt(current, engine::PackageEvidence{"run/1/other", true});
        const auto previous = attempt(current, {});
        Assert::AreEqual(size_t{1}, absent.steps.size());
        Assert::AreEqual(size_t{1}, swapped.steps.size());
        Assert::AreEqual(size_t{2}, previous.steps.size());
        for (const auto *report : {&absent, &swapped, &previous})
        {
            Assert::IsTrue(report->status == Status::Failed);
            Assert::IsTrue(report->steps.back().engine->status == engine::Status::EvidenceUnavailable);
        }
    }

    TEST_METHOD(ReportsNativeFailureAndCancellationWithoutRunningTheNextStep)
    {
        const auto selected = package_plan();
        OfflineOperation port;
        bool cancelled = false;
        bool cancel_on_run = false;
        const Effects effects{
            .engine =
                [&](Step &step) {
                    dh::testing::expect_value(
                        step.run_engine({}, {}, "run/1", port, port, [&](const auto &, const auto &) {
                            cancelled = cancel_on_run;
                            return dh::Result<engine::CompletedOperation>::success(
                                engine::CompletedOperation{47, {}, "child diagnostic"});
                        }));
                    return dh::Result<int>::success(0);
                },
            .cancelled = [&] { return cancelled; },
        };
        const auto failed = execute(selected, effects);
        Assert::IsTrue(failed.status == Status::Failed);
        Assert::AreEqual(size_t{1}, failed.steps.size());
        Assert::AreEqual(47, failed.steps.front().engine->native_exit_code);
        Assert::IsTrue(failed.steps.front().engine->diagnostic == "child diagnostic");

        cancel_on_run = true;
        const auto stopped = execute(selected, effects);
        Assert::IsTrue(stopped.status == Status::Cancelled);
        Assert::AreEqual(size_t{1}, stopped.steps.size());
        Assert::IsTrue(stopped.steps.front().engine->diagnostic == "child diagnostic");
    }
};
} // namespace dh::execution
