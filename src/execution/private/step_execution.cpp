#include <execution/step_execution.hpp>
#include <result/throwing_boundary.hpp>
#include <stdexcept>
#include <workflow/planning.hpp>

namespace dh::execution
{
namespace
{
bool requires_verification(const ResolvedPlan &plan,
                           const std::function<void(const EnvironmentPlan &)> &verify)
{
    for (const auto &step : plan.steps())
    {
        if (step.package.content_policy)
        {
            dh::legacy::value_or_throw(
                require_content_policy_scenes(*step.package.content_policy, !step.package.scenes.empty()));
        }
    }

    const bool qualified =
        std::ranges::any_of(plan.steps(), [](const auto &step) { return step.build && step.build->target; });
    const auto &environment = plan.environment();
    const bool setup = !plan.steps().empty() && plan.steps().front().operation == Operation::Setup;
    if (!environment.machine_installs.empty())
    {
        throw std::invalid_argument("Complete managed machine setup in a separate worker invocation");
    }

    if (setup || qualified || environment.recipe_version ||
        environment.recipe != environment::engine_default_recipe)
    {
        if (!verify || (environment.status != EnvironmentPlanStatus::Ready &&
                        environment.status != EnvironmentPlanStatus::Preparable))
        {
            throw std::invalid_argument("The workflow environment is not ready for execution");
        }

        return true;
    }

    return false;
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

void verify_producer(const ResolvedStep &step, const Result &result)
{
    const auto producer = producer_of(step);
    if (producer &&
        (producer >= result.steps.size() || result.steps[producer - 1].status != Status::Succeeded))
    {
        throw std::logic_error("The plan did not complete the bound producer step");
    }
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

EngineResult perform_engine(const engine::LowerRequest &request, const engine::LowerPort &lower,
                            const engine::CollectPort &collect, const RunWork &run,
                            const Cancellation &cancelled)
{
    const auto lowered = dh::legacy::value_or_throw(lower.lower(request));
    if (lowered.status != engine::Status::Ready)
    {
        return {lowered.status, lowered.expected, 0, {}, lowered.diagnostic};
    }

    if (lowered.work.empty())
    {
        return {engine::Status::Blocked, lowered.expected, 0, {}, "Engine produced no executable work"};
    }

    engine::CompletedOperation completed{0};
    for (const auto &work : lowered.work)
    {
        if (is_cancelled(cancelled))
        {
            break;
        }

        completed = dh::legacy::value_or_throw(run(request, work));
        if (completed.exit_code != 0)
        {
            break;
        }
    }

    if (is_cancelled(cancelled))
    {
        return {engine::Status::ExecutionFailed,
                lowered.expected,
                completed.exit_code,
                {},
                std::move(completed.diagnostic)};
    }

    return collect_result(collect, lowered.expected, completed, request.output);
}

int perform_step(Step &step, const Effects &effects, const Result &result)
{
    verify_producer(step.resolved(), result);
    if (effects.before_step)
    {
        effects.before_step();
    }

    if (is_cancelled(effects.cancelled))
    {
        return 0;
    }

    const auto &perform = effect_for(step.resolved(), effects);
    if (!perform)
    {
        throw std::logic_error("The plan has no effect for the selected step");
    }

    return perform(step);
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

const EngineResult &Step::run_engine(const engine::ProbeResult &observed,
                                     const std::filesystem::path &project,
                                     const std::filesystem::path &output, const engine::LowerPort &lower,
                                     const engine::CollectPort &collect, const RunWork &run)
{
    if (result.engine)
    {
        throw std::logic_error("The engine operation already ran for this step");
    }

    const auto bound = step.engine_operation();
    const engine::LowerRequest request{observed, bound, host, project, output};
    auto outcome = perform_engine(request, lower, collect, run, cancelled);
    outcome.output = output;
    return result.engine.emplace(std::move(outcome));
}

Result execute(const ResolvedPlan &plan, const Effects &effects)
{
    Result result{plan.workflow(), plan.host()};
    if (is_cancelled(effects.cancelled))
    {
        result.status = Status::Cancelled;
        return result;
    }

    if (requires_verification(plan, effects.verify_environment))
    {
        effects.verify_environment(plan.environment());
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
        try
        {
            result.exit_code = perform_step(step, effects, result);
        }
        catch (...)
        {
            record.status = is_cancelled(effects.cancelled) ? Status::Cancelled : Status::Failed;
            result.status = record.status;
            result.exit_code = 1;
            result.failure = std::current_exception();
            return result;
        }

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
