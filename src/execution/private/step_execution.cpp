#include <execution/step_execution.hpp>
#include <workflow/planning.hpp>

namespace dh::execution
{
namespace
{
dh::Result<bool> requires_verification(const ResolvedPlan &plan,
                                       const std::function<dh::Result<void>(const EnvironmentPlan &)> &verify)
{
    for (const auto &step : plan.steps())
    {
        if (step.package.content_policy)
        {
            auto permitted =
                require_content_policy_scenes(*step.package.content_policy, !step.package.scenes.empty());
            if (auto *error = permitted.error_if())
            {
                return dh::Result<bool>::failure(std::move(*error));
            }
        }
    }

    const bool qualified =
        std::ranges::any_of(plan.steps(), [](const auto &step) { return step.build && step.build->target; });
    const auto &environment = plan.environment();
    const bool setup = !plan.steps().empty() && plan.steps().front().operation == Operation::Setup;
    if (!environment.machine_installs.empty())
    {
        return dh::Result<bool>::failure(
            {ErrorCode::InvalidInput, "Complete managed machine setup in a separate worker invocation"});
    }

    if (setup || qualified || environment.recipe_version ||
        environment.recipe != environment::engine_default_recipe)
    {
        if (!verify || (environment.status != EnvironmentPlanStatus::Ready &&
                        environment.status != EnvironmentPlanStatus::Preparable))
        {
            return dh::Result<bool>::failure(
                {ErrorCode::InvalidInput, "The workflow environment is not ready for execution"});
        }

        return dh::Result<bool>::success(true);
    }

    return dh::Result<bool>::success(false);
}

bool is_cancelled(const Cancellation &cancelled)
{
    return cancelled && cancelled();
}

const StepEffect &effect_for(const ResolvedStep &step, const Effects &effects)
{
    if (step.secret)
    {
        return effects.secret;
    }

    if (step.publish || step.archive_publish)
    {
        return effects.publish;
    }

    if (step.editor_bundle)
    {
        return effects.editor;
    }

    return effects.engine;
}

size_t producer_of(const ResolvedStep &step)
{
    if (step.publish)
    {
        return step.publish->package_step;
    }

    if (step.archive_publish)
    {
        return step.archive_publish->producer_step;
    }

    return step.editor_bundle ? step.editor_bundle->build_step : 0;
}

dh::Result<void> verify_producer(const ResolvedStep &step, const Result &result)
{
    const auto producer = producer_of(step);
    if (producer &&
        (producer >= result.steps.size() || result.steps[producer - 1].status != Status::Succeeded))
    {
        return dh::Result<void>::failure(
            {ErrorCode::InvalidState, "The plan did not complete the bound producer step"});
    }

    return dh::Result<void>::success();
}

bool evidence_under(const std::filesystem::path &path, const std::filesystem::path &output)
{
    if (output.empty() || path.empty())
    {
        return false;
    }

    const auto relative = path.lexically_normal().lexically_relative(output.lexically_normal());
    return !relative.empty() && relative != "." && *relative.begin() != "..";
}

bool evidence_from(const engine::Product &product, const std::filesystem::path &output)
{
    if (const auto *build = std::get_if<engine::BuildEvidence>(&product))
    {
        return evidence_under(build->receipt, output);
    }

    if (const auto *smoke = std::get_if<engine::SmokeEvidence>(&product))
    {
        return evidence_under(smoke->report, output) && evidence_under(smoke->log, output);
    }

    if (const auto *package = std::get_if<engine::PackageEvidence>(&product))
    {
        return (!package->inventory_verified && package->archive == output) ||
               evidence_under(package->archive, output);
    }

    return true;
}

EngineResult collect_result(const engine::CollectPort &collect, engine::EvidenceKind expected,
                            const engine::CompletedOperation &completed, const std::filesystem::path &output)
{
    if (completed.exit_code != 0)
    {
        return {engine::Status::ExecutionFailed, expected, completed.exit_code, {}, completed.diagnostic};
    }

    auto collected = collect.collect(expected, completed);
    auto diagnostic = collected.diagnostic.empty() ? completed.diagnostic : std::move(collected.diagnostic);
    if (collected.status != engine::Status::Ready)
    {
        return {collected.status, expected, 0, {}, std::move(diagnostic)};
    }

    if (!engine::matches_evidence(expected, collected.product) || collected.product != completed.product ||
        !evidence_from(collected.product, output))
    {
        return {engine::Status::EvidenceUnavailable,
                expected,
                0,
                {},
                "Collected engine evidence does not belong to the current operation output"};
    }

    return {engine::Status::Ready, expected, 0, std::move(collected.product), std::move(diagnostic)};
}

dh::Result<EngineResult> perform_engine(const engine::LowerRequest &request, const engine::LowerPort &lower,
                                        const engine::CollectPort &collect, const RunWork &run,
                                        const Cancellation &cancelled)
{
    auto lowering = lower.lower(request);
    if (auto *error = lowering.error_if())
    {
        return dh::Result<EngineResult>::failure(std::move(*error));
    }

    const auto &lowered = *lowering.value_if();
    if (lowered.status != engine::Status::Ready)
    {
        return dh::Result<EngineResult>::success(
            EngineResult{lowered.status, lowered.expected, 0, {}, lowered.diagnostic});
    }

    if (lowered.work.empty())
    {
        return dh::Result<EngineResult>::success(EngineResult{
            engine::Status::Blocked, lowered.expected, 0, {}, "Engine produced no executable work"});
    }

    engine::CompletedOperation completed{0};
    for (const auto &work : lowered.work)
    {
        if (is_cancelled(cancelled))
        {
            break;
        }

        if (!run)
        {
            return dh::Result<EngineResult>::failure(
                {ErrorCode::InvalidState, std::bad_function_call{}.what()});
        }

        auto ran = run(request, work);
        if (auto *error = ran.error_if())
        {
            return dh::Result<EngineResult>::failure(std::move(*error));
        }

        completed = std::move(*ran.value_if());
        if (completed.exit_code != 0)
        {
            break;
        }
    }

    if (is_cancelled(cancelled))
    {
        return dh::Result<EngineResult>::success(EngineResult{engine::Status::ExecutionFailed,
                                                              lowered.expected,
                                                              completed.exit_code,
                                                              {},
                                                              std::move(completed.diagnostic)});
    }

    return dh::Result<EngineResult>::success(
        collect_result(collect, lowered.expected, completed, request.output));
}

dh::Result<int> perform_step(Step &step, const Effects &effects, const Result &result)
{
    auto producer = verify_producer(step.resolved(), result);
    if (auto *error = producer.error_if())
    {
        return dh::Result<int>::failure(std::move(*error));
    }

    if (effects.before_step)
    {
        auto ready = effects.before_step();
        if (auto *error = ready.error_if())
        {
            return dh::Result<int>::failure(std::move(*error));
        }
    }

    if (is_cancelled(effects.cancelled))
    {
        return dh::Result<int>::success(0);
    }

    const auto &perform = effect_for(step.resolved(), effects);
    if (!perform)
    {
        return dh::Result<int>::failure(
            {ErrorCode::InvalidState, "The plan has no effect for the selected step"});
    }

    return perform(step);
}

void record_failure(Result &result, Error error, const Cancellation &cancelled)
{
    result.status =
        error.code == ErrorCode::Cancelled || is_cancelled(cancelled) ? Status::Cancelled : Status::Failed;
    result.exit_code = 1;
    result.failure.emplace(std::move(error));
}

dh::Result<void> verify_environment(const ResolvedPlan &plan, const Effects &effects)
{
    auto required = requires_verification(plan, effects.verify_environment);
    if (auto *error = required.error_if())
    {
        return dh::Result<void>::failure(std::move(*error));
    }

    return *required.value_if() ? effects.verify_environment(plan.environment())
                                : dh::Result<void>::success();
}
} // namespace

Step::Step(const ResolvedStep &step, HostTarget host, const Cancellation &cancelled, StepResult &result)
    : step(step), host(host), cancelled(cancelled), result(result)
{
}

size_t Step::index() const
{
    return result.index;
}

const ResolvedStep &Step::resolved() const
{
    return step;
}

dh::Result<std::reference_wrapper<const EngineResult>> Step::run_engine(const engine::ProbeResult &observed,
                                                                        const std::filesystem::path &project,
                                                                        const std::filesystem::path &output,
                                                                        const engine::LowerPort &lower,
                                                                        const engine::CollectPort &collect,
                                                                        const RunWork &run)
{
    if (result.engine)
    {
        return dh::Result<std::reference_wrapper<const EngineResult>>::failure(
            {ErrorCode::InvalidState, "The engine operation already ran for this step"});
    }

    const auto bound = step.engine_operation();
    const engine::LowerRequest request{observed, bound, host, project, output};
    auto outcome = perform_engine(request, lower, collect, run, cancelled);
    if (auto *error = outcome.error_if())
    {
        return dh::Result<std::reference_wrapper<const EngineResult>>::failure(std::move(*error));
    }

    outcome.value_if()->output = output;
    return dh::Result<std::reference_wrapper<const EngineResult>>::success(
        std::cref(result.engine.emplace(std::move(*outcome.value_if()))));
}

Result execute(const ResolvedPlan &plan, const Effects &effects)
{
    Result result{plan.workflow(), plan.host()};
    if (is_cancelled(effects.cancelled))
    {
        result.status = Status::Cancelled;
        return result;
    }

    auto verified = verify_environment(plan, effects);
    if (auto *error = verified.error_if())
    {
        record_failure(result, std::move(*error), effects.cancelled);
        return result;
    }

    for (const auto &resolved : plan.steps())
    {
        if (is_cancelled(effects.cancelled))
        {
            break;
        }

        auto &record = result.steps.emplace_back(StepResult{result.steps.size() + 1, resolved.operation});
        if (resolved.operation == Operation::Setup)
        {
            continue;
        }

        Step step(resolved, plan.host(), effects.cancelled, record);
        auto attempted = perform_step(step, effects, result);
        if (auto *error = attempted.error_if())
        {
            record_failure(result, std::move(*error), effects.cancelled);
            record.status = result.status;
            return result;
        }

        result.exit_code = *attempted.value_if();

        if (is_cancelled(effects.cancelled))
        {
            record.status = Status::Cancelled;
            break;
        }

        const bool engine_failed = record.engine && record.engine->status != engine::Status::Ready;
        if (result.exit_code != 0 || engine_failed)
        {
            record.status = Status::Failed;
            result.status = Status::Failed;
            result.exit_code = result.exit_code ? result.exit_code : 1;
            return result;
        }
    }

    if (is_cancelled(effects.cancelled))
    {
        result.status = Status::Cancelled;
    }

    return result;
}
} // namespace dh::execution
