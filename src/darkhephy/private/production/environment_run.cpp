#include "environment_run.hpp"
#include "darkhephy/environment/dependency_inspection.hpp"
#include "workflow_runtime.hpp"
#include <darkhephy/models/path_text.hpp>
#include <darkhephy/platform_contracts/effects.hpp>
#include <fstream>

namespace dh::production
{
using platform::cancellation_requested;
using platform::watch_cancellation;

void stop_if_cancelled()
{
    if (cancellation_requested())
    {
        throw std::runtime_error("Run cancelled");
    }
}

void prepare_workflow_dependencies(std::span<const provisioning::Action> actions,
                                   const OperatorProfile &operator_profile, EnvironmentRunReport &report)
{
    provisioning::prepare_dependencies(
        actions, worker_dependency_root,
        [&] {
            const auto current = operator_profile.current();
            return current ? current->preparation : provisioning::Grants{};
        },
        report.preparation, cancellation_requested);
}

std::string_view preparation_failure_name(provisioning::Failure failure)
{
    switch (failure)
    {
    case provisioning::Failure::Denied:
        return "denied";
    case provisioning::Failure::Unavailable:
        return "unavailable";
    case provisioning::Failure::Conflict:
        return "conflict";
    case provisioning::Failure::Integrity:
        return "integrity";
    case provisioning::Failure::Cancelled:
        return "cancelled";
    }

    throw std::logic_error("Unknown preparation failure");
}

void write_environment_report(const fs::path &out, const EnvironmentPlan &plan,
                              const EnvironmentRunReport &report, std::string_view error)
{
    using artifacts::json_string;

    const auto path = out / environment_report_filename;
    std::ofstream stream(path, std::ios::binary);
    const auto status = error.empty() ? "verified" : cancellation_requested() ? "cancelled" : "failed";
    stream << "{\"recipe\":" << json_string(plan.recipe) << ",\"status\":" << json_string(status);
    if (!error.empty())
    {
        stream << ",\"reason\":" << json_string(error);
    }

    stream << ",\"preparation\":[";
    std::string_view separator;
    for (const auto &[action, result] : report.preparation)
    {
        stream << separator << "{\"kind\":" << json_string(environment::kind_name(action->id.kind))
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
            const auto &failure = std::get<provisioning::Unavailable>(result);
            stream << ",\"outcome\":\"failed\",\"failure\":"
                   << json_string(preparation_failure_name(failure.failure))
                   << ",\"reason\":" << json_string(failure.reason);
        }

        stream << '}';
        separator = ",";
    }

    stream << ']';
    if (!plan.engine_setup.empty() && fs::is_directory(out / source_setup_directory))
    {
        stream << ",\"source_setup\":" << json_string(source_setup_directory);
    }

    stream << ",\"requirements\":[";
    separator = "";
    for (const auto &dependency : report.verification.requirements)
    {
        const auto &id = dependency.id;
        const auto &inspection = dependency.inspection;
        stream << separator << "{\"kind\":" << json_string(environment::kind_name(id.kind))
               << ",\"name\":" << json_string(id.name)
               << ",\"required_version\":" << json_string(environment::version_text(inspection.required))
               << ",\"inspection\":" << json_string(environment::state_name(inspection.state))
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
    stream.close();
    if (!stream)
    {
        throw std::runtime_error("Could not write " + generic_path_utf8(path));
    }
}

void activate_environment(const EnvironmentPlan &plan, const EnvironmentInspection &verified,
                          platform::ProcessContext &process, bool checkout_pending)
{
    provisioning::activate_dependencies(plan.requirements, verified.requirements, verified.unresolved_recipe,
                                        worker_dependency_root, process, checkout_pending);
}
} // namespace dh::production
