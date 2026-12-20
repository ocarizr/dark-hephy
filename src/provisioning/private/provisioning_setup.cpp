#include "darkhephy/environment/dependency_inspection.hpp"
#include "darkhephy/provisioning/provisioning.hpp"
#include <algorithm>

namespace dh::provisioning
{
namespace
{
std::string activation_name(const environment::RequirementId &id)
{
    auto name = id.name;
    for (auto &c : name)
    {
        if (c >= 'a' && c <= 'z')
        {
            c = static_cast<char>(c - 'a' + 'A');
        }
    }

    return (id.kind == environment::RequirementKind::tool ? "DARKHEPHY_TOOL_" : "DARKHEPHY_SDK_") + name;
}

} // namespace

void activate_dependencies(std::span<const PlannedDependency> planned,
                           std::span<const DependencyInspection> verified, std::string_view unresolved_recipe,
                           const RootReader &read_root, platform::ProcessContext &process,
                           bool checkout_pending)
{
    if (!unresolved_recipe.empty())
    {
        throw std::runtime_error(std::string(unresolved_recipe));
    }

    if (!std::ranges::equal(
            planned, verified, [](const PlannedDependency &old, const DependencyInspection &current) {
                return old.dependency.id == current.id && old.dependency.from_engine == current.from_engine &&
                       old.dependency.inspection.required == current.inspection.required;
            }))
    {
        throw std::runtime_error("The selected environment changed during the run");
    }

    const auto root = read_root();
    for (size_t index = 0; index < verified.size(); ++index)
    {
        const auto &dependency = verified[index];
        const auto &id = dependency.id;
        const auto &inspection = dependency.inspection;
        if (checkout_pending && dependency.scope == DependencyScope::Checkout &&
            planned[index].disposition == DependencyDisposition::Preparable &&
            inspection.state == environment::InspectionState::missing)
        {
            continue;
        }

        if (inspection.state != environment::InspectionState::satisfied)
        {
            throw std::runtime_error("Could not verify " + std::string(environment::kind_name(id.kind)) +
                                     " " + id.name + ": " + inspection.detected.detail);
        }

        if (!dependency.from_engine)
        {
            auto installation = dependency_installation(root, id);
            if (id.kind == environment::RequirementKind::tool)
            {
                installation = custom_installation_payload(installation, id.kind);
            }

            process.environment.emplace(activation_name(id), std::move(installation));
        }
    }
}

void prepare_dependencies(std::span<const Action> actions, const RootReader &root,
                          const GrantsReader &read_grants, std::vector<PreparationRecord> &records,
                          const Cancellation &cancelled)
{
    for (const auto &action : actions)
    {
        if (cancelled && cancelled())
        {
            throw std::runtime_error("Run cancelled");
        }

        try
        {
            // Reload operator policy for every action, independently of the plan.
            const auto current = read_grants();
            const auto outcome = prepare(action, root(), current, cancelled);
            records.push_back({&action, outcome});
        }
        catch (const provisioning::Error &error)
        {
            records.push_back({&action, provisioning::Unavailable{error.failure, error.what()}});
            throw;
        }
        catch (const std::exception &error)
        {
            records.push_back(
                {&action, provisioning::Unavailable{provisioning::Failure::Unavailable, error.what()}});
            throw;
        }
    }
}

Preview preview_dependency(const DependencyInspection &dependency, const RootReader &root,
                           const GrantsReader &read_grants)
{
    if (dependency.from_engine || !dependency.inspection.required.minimum() ||
        dependency.inspection.required.minimum() != dependency.inspection.required.maximum())
    {
        return provisioning::Unavailable{provisioning::Failure::Unavailable,
                                         "No supported preparation for this requirement"};
    }

    const auto grants = read_grants();
    return preview(dependency.id, dependency.inspection.required, root(), grants);
}
} // namespace dh::provisioning
