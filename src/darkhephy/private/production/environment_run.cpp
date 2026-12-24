#include "production/workflow_run.hpp"
#include <environment/dependency_inspection.hpp>
#include <fstream>
#include <platform_contracts/effects.hpp>
#include <platform_contracts/publication_paths.hpp>
#include <unreal/environment.hpp>

namespace dh::production
{
using platform::cancellation_requested;
using platform::watch_cancellation;

Result<void> check_stop()
{
    if (cancellation_requested())
    {
        return Result<void>::failure({ErrorCode::Cancelled, "Run cancelled"});
    }

    return Result<void>::success();
}

Result<void> prepare_workflow_dependencies(std::span<const provisioning::Action> actions,
                                           const OperatorProfile &operator_profile,
                                           EnvironmentRunReport &report)
{
    return provisioning::prepare_dependencies(
        actions, worker_dependency_root,
        [&] {
            auto loaded = operator_profile.current();
            if (auto *error = loaded.error_if())
            {
                return Result<provisioning::Grants>::failure(std::move(*error));
            }

            auto &profile = *loaded.value_if();
            return Result<provisioning::Grants>::success(profile ? std::move(profile->preparation)
                                                                 : provisioning::Grants{});
        },
        report.preparation, cancellation_requested);
}

namespace
{
Result<std::string_view> preparation_failure_name(provisioning::Failure failure)
{
    switch (failure)
    {
    case provisioning::Failure::Denied:
        return Result<std::string_view>::success("denied");
    case provisioning::Failure::Unavailable:
        return Result<std::string_view>::success("unavailable");
    case provisioning::Failure::Conflict:
        return Result<std::string_view>::success("conflict");
    case provisioning::Failure::Integrity:
        return Result<std::string_view>::success("integrity");
    case provisioning::Failure::Cancelled:
        return Result<std::string_view>::success("cancelled");
    }

    return Result<std::string_view>::failure({ErrorCode::InvalidState, "Unknown preparation failure"});
}

Result<void> write_preparation(std::ostream &stream, const EnvironmentRunReport &report)
{
    using artifacts::json_string;
    stream << ",\"preparation\":[";
    std::string_view separator;
    for (const auto &[action, result] : report.preparation)
    {
        auto kind = environment::kind_name(action->id.kind);
        if (auto *error = kind.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        stream << separator << "{\"kind\":" << json_string(*kind.value_if())
               << ",\"name\":" << json_string(action->id.name)
               << ",\"action\":" << json_string(provisioning::action_name(action->provider))
               << ",\"version\":" << json_string(environment::version_text(action->version));
        if (const auto *outcome = std::get_if<provisioning::Outcome>(&result))
        {
            stream << ",\"outcome\":"
                   << json_string(*outcome == provisioning::Outcome::Installed ? "installed" : "reused");
        }
        else
        {
            const auto *failure = std::get_if<provisioning::Unavailable>(&result);
            if (!failure)
            {
                return Result<void>::failure(
                    {ErrorCode::InvalidState, "Missing dependency preparation outcome"});
            }

            auto name = preparation_failure_name(failure->failure);
            if (auto *error = name.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            stream << ",\"outcome\":\"failed\",\"failure\":" << json_string(*name.value_if())
                   << ",\"reason\":" << json_string(failure->reason);
        }

        stream << '}';
        separator = ",";
    }

    stream << ']';
    return Result<void>::success();
}

Result<void> write_requirements(std::ostream &stream, const EnvironmentRunReport &report)
{
    using artifacts::json_string;
    stream << ",\"requirements\":[";
    std::string_view separator;
    for (const auto &dependency : report.verification.requirements)
    {
        const auto &id = dependency.id;
        const auto &inspection = dependency.inspection;
        auto kind = environment::kind_name(id.kind);
        if (auto *error = kind.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto state = environment::state_name(inspection.state);
        if (auto *error = state.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        stream << separator << "{\"kind\":" << json_string(*kind.value_if())
               << ",\"name\":" << json_string(id.name)
               << ",\"required_version\":" << json_string(environment::version_text(inspection.required))
               << ",\"inspection\":" << json_string(*state.value_if())
               << ",\"detail\":" << json_string(inspection.detected.detail);
        if (inspection.detected.version)
        {
            stream << ",\"detected_version\":"
                   << json_string(environment::version_text(*inspection.detected.version));
        }

        stream << '}';
        separator = ",";
    }

    stream << "]}\n";
    return Result<void>::success();
}

Result<void> write_source_setup(std::ostream &stream, const EnvironmentPlan &plan, const fs::path &out)
{
    if (!plan.engine_setup.empty())
    {
        auto directory = filesystem_test(out / source_setup_directory, fs::is_directory);
        if (auto *error = directory.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (*directory.value_if())
        {
            stream << ",\"source_setup\":" << artifacts::json_string(source_setup_directory);
        }
    }

    return Result<void>::success();
}

Result<void> environment_write_error(const fs::path &path)
{
    auto display = platform::generic_path_to_utf8(path);
    if (auto *error = display.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::failure({ErrorCode::IoFailure, "Could not write " + *display.value_if()});
}
} // namespace

Result<void> write_environment_report(const fs::path &out, const EnvironmentPlan &plan,
                                      const EnvironmentRunReport &report, std::string_view failure)
{
    using artifacts::json_string;

    const auto path = out / environment_report_filename;
    std::ofstream stream(path, std::ios::binary);
    if (!stream)
    {
        return environment_write_error(path);
    }

    const auto status = failure.empty() ? "verified" : cancellation_requested() ? "cancelled" : "failed";
    stream << "{\"recipe\":" << json_string(plan.recipe) << ",\"status\":" << json_string(status);
    if (!failure.empty())
    {
        stream << ",\"reason\":" << json_string(failure);
    }

    auto preparation = write_preparation(stream, report);
    if (auto *error = preparation.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto setup = write_source_setup(stream, plan, out);
    if (auto *error = setup.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto requirements = write_requirements(stream, report);
    if (auto *error = requirements.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    stream.close();
    return stream ? Result<void>::success() : environment_write_error(path);
}

Result<void> activate_environment(const EnvironmentPlan &plan, const EnvironmentInspection &verified,
                                  platform::ProcessContext &process, bool checkout_pending)
{
    return provisioning::activate_dependencies(plan.requirements, verified.requirements,
                                               verified.unresolved_recipe, worker_dependency_root, process,
                                               checkout_pending);
}

Result<EnvironmentInspection> WorkflowRun::inspect_source() const
{
    auto clear = require_machine_recovery_clear(o);
    if (auto *error = clear.error_if())
    {
        return Result<EnvironmentInspection>::failure(std::move(*error));
    }

    // The isolated producer revalidates its source itself. Refresh the machine requirements here.
    if (isolated_ugs)
    {
        return inspect_source_handoff(o, file, plan, *source_engine);
    }

    auto engine = reinspect_unreal_source(*source_engine, plan.host());
    if (auto *error = engine.error_if())
    {
        return Result<EnvironmentInspection>::failure(std::move(*error));
    }

    return inspect_source_handoff(o, file, plan, *engine.value_if());
}

Result<void> WorkflowRun::before_step() const
{
    return source_engine ? require_machine_recovery_clear(o) : Result<void>::success();
}

Result<void> WorkflowRun::prepare_source(const EnvironmentPlan &selected_plan, EnvironmentRunReport &report)
{
    if (!source_engine || !plan.environment_selection().setup)
    {
        return Result<void>::success();
    }

    if (!selected_plan.engine_setup.empty())
    {
        auto reported =
            o.report.path({application::RunPathKind::SourceToolsPreparation, out / source_setup_directory});
        if (auto *error = reported.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    const auto verify_prerequisites = [&](const UnrealEngineLifecycle &current) -> Result<void> {
        auto clear = require_machine_recovery_clear(o);
        if (auto *error = clear.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (selected_plan.recipe_version)
        {
            auto source = inspect_source_handoff(o, file, plan, current);
            if (auto *error = source.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            report.verification = std::move(*source.value_if());
            return activate_environment(selected_plan, report.verification, process, true);
        }

        return Result<void>::success();
    };
    auto prepared = prepare_unreal_source(*source_engine, plan.host(), unreal_step_operations(plan.steps()),
                                          selected_plan.engine_setup, out / source_setup_directory, process,
                                          verify_prerequisites);
    if (auto *error = prepared.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (selected_plan.recipe_version)
    {
        auto source = inspect_source();
        if (auto *error = source.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        report.verification = std::move(*source.value_if());
        return activate_environment(selected_plan, report.verification, process);
    }

    return Result<void>::success();
}

Result<void> WorkflowRun::verify_worker_environment(const EnvironmentPlan &selected_plan,
                                                    EnvironmentRunReport &report)
{
    auto before = check_stop();
    if (auto *error = before.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const bool setup = plan.environment_selection().setup;
    if (selected_plan.recipe_version)
    {
        auto source = inspect_source();
        if (auto *error = source.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        report.verification = std::move(*source.value_if());
        auto machine = provisioning::verify_machine_requirements(report.verification.requirements);
        if (auto *error = machine.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    auto prepared = prepare_workflow_dependencies(selected_plan.actions, operator_profile, report);
    if (auto *error = prepared.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto after = check_stop();
    if (auto *error = after.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto verified = selected_plan.recipe_version
                        ? inspect_source()
                        : inspect_workflow_environment(o, file, plan.environment_selection(), true,
                                                       setup && source_engine != nullptr);
    if (auto *error = verified.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    report.verification = std::move(*verified.value_if());
    auto activated = activate_environment(selected_plan, report.verification, process,
                                          !selected_plan.engine_setup.empty());
    if (auto *error = activated.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto source = prepare_source(selected_plan, report);
    if (auto *error = source.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (has_engine_steps)
    {
        auto refreshed = refresh_engine();
        if (auto *error = refreshed.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        for (const auto &step : plan.steps())
        {
            auto qualified = qualify_step(step);
            if (auto *error = qualified.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
    }

    return check_stop();
}

Result<void> WorkflowRun::verify(const EnvironmentPlan &selected_plan)
{
    EnvironmentRunReport report;
    auto verified = verify_worker_environment(selected_plan, report);
    const auto *failure = verified.error_if();
    auto written =
        write_environment_report(out, selected_plan, report, failure ? failure->message : std::string_view{});
    if (!verified)
    {
        return verified;
    }

    if (!written)
    {
        return written;
    }

    return o.report.path({application::RunPathKind::VerifiedEnvironment, out / environment_report_filename});
}
} // namespace dh::production
