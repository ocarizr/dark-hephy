#include <algorithm>
#include <environment/dependency_inspection.hpp>
#include <provisioning/preparation.hpp>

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

Result<void> activate_dependencies(std::span<const PlannedDependency> planned,
                                   std::span<const DependencyInspection> verified,
                                   std::string_view unresolved_recipe, const RootReader &read_root,
                                   platform::ProcessContext &process, bool checkout_pending)
{
    if (!unresolved_recipe.empty())
    {
        return Result<void>::failure({ErrorCode::Unavailable, std::string(unresolved_recipe)});
    }

    if (!std::ranges::equal(
            planned, verified, [](const PlannedDependency &old, const DependencyInspection &current) {
                return old.dependency.id == current.id && old.dependency.from_engine == current.from_engine &&
                       old.dependency.inspection.required == current.inspection.required;
            }))
    {
        return Result<void>::failure(
            {ErrorCode::InvalidState, "The selected environment changed during the run"});
    }

    if (!read_root)
    {
        return Result<void>::failure({ErrorCode::InvalidState, "Missing worker dependency root reader"});
    }

    auto root = read_root();
    if (auto *error = root.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    decltype(process.environment) additions;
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
            auto kind = environment::kind_name(id.kind);
            if (auto *error = kind.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            return Result<void>::failure(
                {ErrorCode::Unavailable, "Could not verify " + std::string(*kind.value_if()) + " " + id.name +
                                             ": " + inspection.detected.detail});
        }

        if (!dependency.from_engine)
        {
            auto installation = dependency_installation(*root.value_if(), id);
            if (auto *error = installation.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            auto path = std::move(*installation.value_if());
            if (id.kind == environment::RequirementKind::tool)
            {
                path = custom_installation_payload(path, id.kind);
            }

            additions.emplace(activation_name(id), std::move(path));
        }
    }

    process.environment.merge(additions);
    return Result<void>::success();
}

Result<void> prepare_dependencies(std::span<const Action> actions, const RootReader &root,
                                  const GrantsReader &read_grants, std::vector<PreparationRecord> &records,
                                  const Cancellation &cancelled)
{
    if (!actions.empty() && (!root || !read_grants))
    {
        return Result<void>::failure(
            {ErrorCode::InvalidState, "Missing dependency preparation input reader"});
    }

    for (const auto &action : actions)
    {
        if (cancelled && cancelled())
        {
            return Result<void>::failure({ErrorCode::Cancelled, "Run cancelled"});
        }

        // Reload operator policy for every action, independently of the plan.
        auto current = read_grants();
        if (auto *error = current.error_if())
        {
            records.push_back({&action, Unavailable{Failure::Unavailable, error->message}});
            return Result<void>::failure(std::move(*error));
        }

        auto directory = root();
        if (auto *error = directory.error_if())
        {
            records.push_back({&action, Unavailable{Failure::Unavailable, error->message}});
            return Result<void>::failure(std::move(*error));
        }

        auto outcome = prepare(action, *directory.value_if(), *current.value_if(), cancelled);
        if (auto *error = outcome.error_if())
        {
            records.push_back({&action, Unavailable{preparation_failure(error->code), error->message}});
            const auto code =
                error->code == ErrorCode::Cancelled ? ErrorCode::Cancelled : ErrorCode::DependencyFailure;
            return Result<void>::failure({code, std::move(error->message)});
        }

        records.push_back({&action, *outcome.value_if()});
    }

    return Result<void>::success();
}

Result<Preview> preview_dependency(const DependencyInspection &dependency, const RootReader &root,
                                   const GrantsReader &read_grants)
{
    if (dependency.from_engine || !dependency.inspection.required.minimum() ||
        dependency.inspection.required.minimum() != dependency.inspection.required.maximum())
    {
        return Result<Preview>::success(
            Unavailable{Failure::Unavailable, "No supported preparation for this requirement"});
    }

    if (!root || !read_grants)
    {
        return Result<Preview>::failure(
            {ErrorCode::InvalidState, "Missing dependency preparation input reader"});
    }

    auto grants = read_grants();
    if (auto *error = grants.error_if())
    {
        return Result<Preview>::failure(std::move(*error));
    }

    auto directory = root();
    if (auto *error = directory.error_if())
    {
        return Result<Preview>::failure(std::move(*error));
    }

    return Result<Preview>::success(
        preview(dependency.id, dependency.inspection.required, *directory.value_if(), *grants.value_if()));
}
} // namespace dh::provisioning
