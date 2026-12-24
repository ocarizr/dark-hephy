#include "render.hpp"
#include "render_names.hpp"
#include <algorithm>
#include <array>
#include <iomanip>
#include <models/json.hpp>
#include <ostream>

namespace dh::cli
{
namespace fs = std::filesystem;

Result<std::string_view> dependency_scope_name(DependencyScope scope)
{
    switch (scope)
    {
    case DependencyScope::Machine:
        return Result<std::string_view>::success("machine");
    case DependencyScope::Checkout:
        return Result<std::string_view>::success("checkout");
    case DependencyScope::Worker:
        return Result<std::string_view>::success("worker");
    }

    return Result<std::string_view>::failure({ErrorCode::InvalidState, "Unknown dependency scope"});
}

Result<void> print_dependency(std::ostream &out, const DependencyInspection &dependency)
{
    const auto &id = dependency.id;
    const auto &result = dependency.inspection;
    auto inspection_state = environment::state_name(result.state);
    if (auto *error = inspection_state.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto kind_name = environment::kind_name(id.kind);
    if (auto *error = kind_name.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    out << *inspection_state.value_if() << ' ' << *kind_name.value_if() << ' ' << id.name << " (required "
        << environment::version_text(result.required);
    if (result.detected.version)
    {
        out << ", detected " << environment::version_text(*result.detected.version);
    }

    out << "): " << result.detected.detail;

    return output_status(out);
}

static Result<void> print_text_environment(std::ostream &out, const EnvironmentPlan &plan)
{
    out << "environment " << plan.recipe;
    if (plan.recipe_version)
    {
        out << " version " << *plan.recipe_version;
    }

    auto status_label = status_name(plan.status);
    if (auto *error = status_label.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    out << " (" << *status_label.value_if() << ")\n";
    if (!plan.reason.empty())
    {
        out << "  " << plan.reason << '\n';
    }

    for (const auto &entry : plan.requirements)
    {
        auto disposition = disposition_name(entry.disposition);
        if (auto *error = disposition.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        out << "  " << *disposition.value_if() << ' ';
        auto print_dependency_result = print_dependency(out, entry.dependency);
        if (auto *error = print_dependency_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (!entry.reason.empty())
        {
            out << ". " << entry.reason;
        }

        out << '\n';
    }

    return output_status(out);
}

static Result<void> print_json_environment(std::ostream &out, const EnvironmentPlan &plan)
{
    using dh::json_string;
    auto status_label = status_name(plan.status);
    if (auto *error = status_label.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    out << ",\"environment\":{\"recipe\":" << json_string(plan.recipe)
        << ",\"status\":" << json_string(*status_label.value_if());
    if (plan.recipe_version)
    {
        out << ",\"recipe_version\":" << *plan.recipe_version;
    }

    if (!plan.reason.empty())
    {
        out << ",\"reason\":" << json_string(plan.reason);
    }

    out << ",\"requirements\":[";
    std::string_view separator;
    for (const auto &entry : plan.requirements)
    {
        const auto &id = entry.dependency.id;
        const auto &inspection = entry.dependency.inspection;
        auto kind_name = environment::kind_name(id.kind);
        if (auto *error = kind_name.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto disposition = disposition_name(entry.disposition);
        if (auto *error = disposition.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto inspection_label = environment::state_name(inspection.state);
        if (auto *error = inspection_label.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        out << separator << "{\"kind\":" << json_string(*kind_name.value_if())
            << ",\"name\":" << json_string(id.name)
            << ",\"required_version\":" << json_string(environment::version_text(inspection.required))
            << ",\"inspection\":" << json_string(*inspection_label.value_if())
            << ",\"disposition\":" << json_string(*disposition.value_if())
            << ",\"detail\":" << json_string(inspection.detected.detail);
        if (entry.dependency.scope != DependencyScope::Worker)
        {
            auto scope_label = dependency_scope_name(entry.dependency.scope);
            if (auto *error = scope_label.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            out << ",\"scope\":" << json_string(*scope_label.value_if());
        }

        if (inspection.detected.version)
        {
            out << ",\"detected_version\":"
                << json_string(environment::version_text(*inspection.detected.version));
        }

        if (!entry.reason.empty())
        {
            out << ",\"reason\":" << json_string(entry.reason);
        }

        out << '}';
        separator = ",";
    }

    out << "]}";

    return output_status(out);
}

Result<void> print_environment(std::ostream &out, const EnvironmentPlan &plan, bool json)
{
    if (plan.status == EnvironmentPlanStatus::Uninspected)
    {
        return output_status(out);
    }

    return json ? print_json_environment(out, plan) : print_text_environment(out, plan);
}

static Result<void> print_setup_text(std::ostream &out, const EnvironmentPlan &plan,
                                     std::string_view authority)
{
    if (plan.status == EnvironmentPlanStatus::Ready)
    {
        out << "  No preparation needed\n";
    }

    for (const auto &action : plan.engine_setup)
    {
        auto source_path = display_path(action.source);
        if (auto *error = source_path.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        out << "  prepare " << action.name << " using " << *source_path.value_if();
        for (const auto &argument : action.arguments)
        {
            out << ' ' << argument;
        }

        out << '\n';
    }

    for (const auto &action : plan.machine_installs)
    {
        const auto &scope = action.install.scope;
        out << "  install_machine_prerequisite " << action.recipe << " revision " << scope.revision << " ("
            << provisioning::platform_name(scope.platform) << ", machine, "
            << provisioning::component_name(scope.component) << ' '
            << environment::version_text(action.install.version) << ", permissions " << action.permission
            << ", restart possible, execution authority " << authority << ")\n";
    }

    for (const auto &action : plan.actions)
    {
        auto kind_name = environment::kind_name(action.id.kind);
        if (auto *error = kind_name.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto source_path = display_path(action.source);
        if (auto *error = source_path.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto destination_path = display_path(action.destination);
        if (auto *error = destination_path.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        out << "  " << provisioning::action_name(action.provider) << ' ' << *kind_name.value_if() << ' '
            << action.id.name << ' ' << environment::version_text(action.version) << " (read "
            << *source_path.value_if()
            << (provisioning::executes_payload(action.provider) ? ", execute installer" : "") << ", write "
            << *destination_path.value_if() << ")\n";
    }

    return output_status(out);
}

static Result<void> print_setup_json(std::ostream &out, const EnvironmentPlan &plan,
                                     std::string_view authority)
{
    using dh::json_string;
    out << ",\"setup\":{\"actions\":[";
    std::string_view separator;
    for (const auto &action : plan.engine_setup)
    {
        auto source_path = display_path(action.source);
        if (auto *error = source_path.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        out << separator << "{\"action\":\"source_engine\",\"name\":" << json_string(action.name)
            << ",\"scope\":\"checkout\",\"effects\":[\"read\",\"write\",\"execute\"],\"source\":"
            << json_string(*source_path.value_if()) << ",\"arguments\":[";
        std::string_view argument_separator;
        for (const auto &argument : action.arguments)
        {
            out << argument_separator << json_string(argument);
            argument_separator = ",";
        }

        out << "]}";
        separator = ",";
    }

    for (const auto &action : plan.machine_installs)
    {
        const auto &scope = action.install.scope;
        auto payload_path = display_path(action.install.payload.file);
        if (auto *error = payload_path.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        out << separator
            << "{\"action\":\"install_machine_prerequisite\",\"recipe\":" << json_string(action.recipe)
            << ",\"revision\":" << json_string(std::to_string(scope.revision))
            << ",\"platform\":" << json_string(provisioning::platform_name(scope.platform))
            << ",\"scope\":\"machine\",\"components\":["
            << json_string(provisioning::component_name(scope.component))
            << "],\"version\":" << json_string(environment::version_text(action.install.version))
            << ",\"permissions\":[" << json_string(action.permission)
            << "],\"restart_possible\":" << (action.restart_possible ? "true" : "false")
            << ",\"execution_authority\":" << json_string(authority)
            << ",\"effects\":[\"read\",\"write\",\"execute\"],\"source\":"
            << json_string(*payload_path.value_if())
            << ",\"sha256\":" << json_string(action.install.payload.sha256);
        if (!action.install.layout_sha256.empty())
        {
            out << ",\"layout_sha256\":" << json_string(action.install.layout_sha256);
        }

        out << '}';
        separator = ",";
    }

    for (const auto &action : plan.actions)
    {
        auto kind_name = environment::kind_name(action.id.kind);
        if (auto *error = kind_name.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto source_path = display_path(action.source);
        if (auto *error = source_path.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto destination_path = display_path(action.destination);
        if (auto *error = destination_path.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        out << separator << "{\"action\":" << json_string(provisioning::action_name(action.provider))
            << ",\"kind\":" << json_string(*kind_name.value_if())
            << ",\"name\":" << json_string(action.id.name)
            << ",\"version\":" << json_string(environment::version_text(action.version))
            << ",\"effects\":[\"read\",\"write\""
            << (provisioning::executes_payload(action.provider) ? ",\"execute\"" : "")
            << "],\"source\":" << json_string(*source_path.value_if())
            << ",\"destination\":" << json_string(*destination_path.value_if());
        if (action.provider != provisioning::Provider::StagedDirectory)
        {
            out << ",\"sha256\":" << json_string(action.identity);
        }

        out << '}';
        separator = ",";
    }

    out << "]}";

    return output_status(out);
}

Result<void> print_setup(std::ostream &out, const EnvironmentPlan &plan, bool json, bool administrator)
{
    const auto authority = administrator ? "administrator_available" : "administrator_required";
    if (json)
    {
        auto print_setup_json_result = print_setup_json(out, plan, authority);
        if (auto *error = print_setup_json_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }
    else
    {
        auto print_setup_text_result = print_setup_text(out, plan, authority);
        if (auto *error = print_setup_text_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    return output_status(out);
}

namespace
{
Result<void> print_doctor_builds(std::ostream &out, const ResolvedPlan &plan)
{
    if (application::has_qualified_build(plan.steps()))
    {
        auto host = host_target_name(plan.host());
        if (auto *error = host.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        out << "host " << *host.value_if() << '\n';
        for (const auto &step : plan.steps())
        {
            if (step.build)
            {
                auto operation = operation_name(step.operation);
                if (auto *error = operation.error_if())
                {
                    return Result<void>::failure(std::move(*error));
                }

                out << *operation.value_if();
                auto print_build_result = print_build(out, *step.build, false);
                if (auto *error = print_build_result.error_if())
                {
                    return Result<void>::failure(std::move(*error));
                }

                out << '\n';
            }
        }
    }

    return output_status(out);
}

Result<void> print_doctor_environment(std::ostream &out, const EnvironmentPlan &environment,
                                      bool administrator)
{
    if (environment.recipe_version)
    {
        auto print_environment_result = print_environment(out, environment, false);
        if (auto *error = print_environment_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (!environment.engine_setup.empty() || !environment.machine_installs.empty())
        {
            auto print_setup_result = print_setup(out, environment, false, administrator);
            if (auto *error = print_setup_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }

        return output_status(out);
    }

    if (!environment.reason.empty())
    {
        out << environment.reason << '\n';
    }
    else if (environment.requirements.empty() && environment.engine_setup.empty())
    {
        out << "No dependency requirements\n";
    }

    if (!environment.engine_setup.empty())
    {
        out << "Source engine preparation available during setup\n";
        auto print_setup_result = print_setup(out, environment, false, administrator);
        if (auto *error = print_setup_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    for (const auto &entry : environment.requirements)
    {
        const auto &dependency = entry.dependency;
        const auto state = dependency.inspection.state;
        auto print_dependency_result = print_dependency(out, dependency);
        if (auto *error = print_dependency_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (!dependency.from_engine && state == environment::InspectionState::incompatible)
        {
            out << ". Use the required dependency version in " << "DARKHEPHY_DEPENDENCY_ROOT";
        }

        out << '\n';
    }

    return output_status(out);
}
} // namespace

Result<void> doctor_workflow(std::ostream &out, const ResolvedPlan &plan,
                             const PublicationReport &destinations, bool json,
                             const EngineLifecycleReport *engine, const SourceSnapshot *source,
                             bool administrator, const GitWorkspace *workspace)
{
    if (json)
    {
        return print_plan(out, plan, destinations, true, engine, source, administrator, workspace);
    }

    if (engine)
    {
        auto print_engine_lifecycle_result = print_engine_lifecycle(out, *engine, false);
        if (auto *error = print_engine_lifecycle_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    auto print_source_result = print_source(out, source, workspace, false);
    if (auto *error = print_source_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto builds = print_doctor_builds(out, plan);
    if (auto *error = builds.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return print_doctor_environment(out, plan.environment(), administrator);
}
} // namespace dh::cli
