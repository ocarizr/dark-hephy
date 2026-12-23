#include "render.hpp"
#include "render_names.hpp"
#include <algorithm>
#include <array>
#include <iomanip>
#include <models/json.hpp>
#include <models/path_text.hpp>
#include <ostream>

namespace dh::cli
{
namespace fs = std::filesystem;

static std::string_view environment_label(auto result)
{
    if (auto *error = result.error_if())
    {
        throw std::logic_error(std::move(error->message));
    }

    return *result.value_if();
}

std::string_view dependency_scope_name(DependencyScope scope)
{
    switch (scope)
    {
    case DependencyScope::Machine:
        return "machine";
    case DependencyScope::Checkout:
        return "checkout";
    case DependencyScope::Worker:
        return "worker";
    }

    throw std::logic_error("Unknown dependency scope");
}

void print_dependency(std::ostream &out, const DependencyInspection &dependency)
{
    const auto &id = dependency.id;
    const auto &result = dependency.inspection;
    out << environment_label(environment::state_name(result.state)) << ' '
        << environment_label(environment::kind_name(id.kind)) << ' ' << id.name << " (required "
        << environment::version_text(result.required);
    if (result.detected.version)
    {
        out << ", detected " << environment::version_text(*result.detected.version);
    }

    out << "): " << result.detected.detail;
}

void print_environment(std::ostream &out, const EnvironmentPlan &plan, bool json)
{
    if (plan.status == EnvironmentPlanStatus::Uninspected)
    {
        return;
    }

    if (!json)
    {
        out << "environment " << plan.recipe;
        if (plan.recipe_version)
        {
            out << " version " << *plan.recipe_version;
        }

        out << " (" << rendered_name(status_name(plan.status)) << ")\n";
        if (!plan.reason.empty())
        {
            out << "  " << plan.reason << '\n';
        }

        for (const auto &entry : plan.requirements)
        {
            out << "  " << rendered_name(disposition_name(entry.disposition)) << ' ';
            print_dependency(out, entry.dependency);
            if (!entry.reason.empty())
            {
                out << ". " << entry.reason;
            }

            out << '\n';
        }

        return;
    }

    using dh::json_string;
    out << ",\"environment\":{\"recipe\":" << json_string(plan.recipe)
        << ",\"status\":" << json_string(rendered_name(status_name(plan.status)));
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
        out << separator << "{\"kind\":" << json_string(environment_label(environment::kind_name(id.kind)))
            << ",\"name\":" << json_string(id.name)
            << ",\"required_version\":" << json_string(environment::version_text(inspection.required))
            << ",\"inspection\":" << json_string(environment_label(environment::state_name(inspection.state)))
            << ",\"disposition\":" << json_string(rendered_name(disposition_name(entry.disposition)))
            << ",\"detail\":" << json_string(inspection.detected.detail);
        if (entry.dependency.scope != DependencyScope::Worker)
        {
            out << ",\"scope\":" << json_string(dependency_scope_name(entry.dependency.scope));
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
}

static void print_setup_text(std::ostream &out, const EnvironmentPlan &plan, std::string_view authority)
{
    if (plan.status == EnvironmentPlanStatus::Ready)
    {
        out << "  No preparation needed\n";
    }

    for (const auto &action : plan.engine_setup)
    {
        out << "  prepare " << action.name << " using " << generic_path_utf8(action.source);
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
        out << "  " << provisioning::action_name(action.provider) << ' '
            << environment_label(environment::kind_name(action.id.kind)) << ' ' << action.id.name << ' '
            << environment::version_text(action.version) << " (read " << generic_path_utf8(action.source)
            << (provisioning::executes_payload(action.provider) ? ", execute installer" : "") << ", write "
            << generic_path_utf8(action.destination) << ")\n";
    }
}

static void print_setup_json(std::ostream &out, const EnvironmentPlan &plan, std::string_view authority)
{
    using dh::json_string;
    out << ",\"setup\":{\"actions\":[";
    std::string_view separator;
    for (const auto &action : plan.engine_setup)
    {
        out << separator << "{\"action\":\"source_engine\",\"name\":" << json_string(action.name)
            << ",\"scope\":\"checkout\",\"effects\":[\"read\",\"write\",\"execute\"],\"source\":"
            << json_string(generic_path_utf8(action.source)) << ",\"arguments\":[";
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
            << json_string(generic_path_utf8(action.install.payload.file))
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
        out << separator << "{\"action\":" << json_string(provisioning::action_name(action.provider))
            << ",\"kind\":" << json_string(environment_label(environment::kind_name(action.id.kind)))
            << ",\"name\":" << json_string(action.id.name)
            << ",\"version\":" << json_string(environment::version_text(action.version))
            << ",\"effects\":[\"read\",\"write\""
            << (provisioning::executes_payload(action.provider) ? ",\"execute\"" : "")
            << "],\"source\":" << json_string(generic_path_utf8(action.source))
            << ",\"destination\":" << json_string(generic_path_utf8(action.destination));
        if (action.provider != provisioning::Provider::StagedDirectory)
        {
            out << ",\"sha256\":" << json_string(action.identity);
        }

        out << '}';
        separator = ",";
    }

    out << "]}";
}

void print_setup(std::ostream &out, const EnvironmentPlan &plan, bool json, bool administrator)
{
    const auto authority = administrator ? "administrator_available" : "administrator_required";
    if (json)
    {
        print_setup_json(out, plan, authority);
    }
    else
    {
        print_setup_text(out, plan, authority);
    }
}

std::string_view machine_outcome_name(provisioning::MachineInstallOutcome outcome)
{
    using enum provisioning::MachineInstallOutcome;
    switch (outcome)
    {
    case Installed:
        return "installed";
    case Reused:
        return "reused";
    case RestartRequired:
        return "restart_required";
    case Failed:
        return "failed";
    case Cancelled:
        return "cancelled";
    case Interrupted:
        return "interrupted";
    }

    throw std::logic_error("Unknown managed machine installation outcome");
}

std::string_view machine_recovery_name(provisioning::MachineRecoveryState state)
{
    using enum provisioning::MachineRecoveryState;
    switch (state)
    {
    case Installing:
        return "installing_or_interrupted";
    case Partial:
        return "partial";
    case CancelledInstall:
        return "cancelled";
    case Restart:
        return "restart_pending";
    }

    throw std::logic_error("Unknown managed machine recovery state");
}

void print_machine_result(std::ostream &out, const provisioning::MachineInstallResult &result)
{
    using dh::json_string;
    out << ",\"outcome\":" << json_string(machine_outcome_name(result.outcome));
    if (result.recovery)
    {
        out << ",\"recovery_state\":" << json_string(machine_recovery_name(*result.recovery));
    }

    if (result.exit_code)
    {
        out << ",\"exit_code\":" << *result.exit_code;
    }

    if (!result.reason.empty())
    {
        out << ",\"reason\":" << json_string(result.reason);
    }

    if (result.verified)
    {
        if (result.verified->version)
        {
            out << ",\"observed_version\":"
                << json_string(environment::version_text(*result.verified->version));
        }

        out << ",\"observation\":" << json_string(result.verified->detail);
    }

    if (!result.diagnostics.empty())
    {
        out << ",\"diagnostics\":" << json_string(result.diagnostics);
    }

    out << "}\n";
}

void print_machine_install(std::ostream &out, const provisioning::MachineInstallAction &action,
                           const provisioning::MachineInstallResult &result)
{
    using dh::json_string;
    out << "{\"action\":\"install_machine_prerequisite\",\"recipe\":" << json_string(action.recipe)
        << ",\"component\":" << json_string(provisioning::component_name(action.install.scope.component))
        << ",\"revision\":" << json_string(std::to_string(action.install.scope.revision))
        << ",\"requested_version\":" << json_string(environment::version_text(action.install.version))
        << ",\"sha256\":" << json_string(action.install.payload.sha256);
    if (!action.install.layout_sha256.empty())
    {
        out << ",\"layout_sha256\":" << json_string(action.install.layout_sha256);
    }

    print_machine_result(out, result);
}
} // namespace dh::cli
