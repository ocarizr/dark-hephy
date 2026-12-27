#include "setup_internals.hpp"
#include <algorithm>
#include <artifacts/publication_compatibility.hpp>
#include <environment/dependency_inspection.hpp>
#include <iterator>
#include <platform_contracts/effects.hpp>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/publication_paths.hpp>
#include <type_traits>

namespace dh::provisioning
{
namespace fs = std::filesystem;

namespace
{
bool supported(const environment::RequirementId &id)
{
    constexpr std::string_view name_characters = "abcdefghijklmnopqrstuvwxyz0123456789_";
    return (id.kind == environment::RequirementKind::tool || id.kind == environment::RequirementKind::sdk) &&
           !id.name.empty() && id.name.front() >= 'a' && id.name.front() <= 'z' &&
           id.name.find_first_not_of(name_characters) == std::string::npos;
}

Result<Action> resolve_staged(const environment::RequirementId &id, environment::Version version,
                              const StagedDirectory &payload, const fs::path &relative,
                              const fs::path &destination, const Cancellation &stop)
{
    if (!payload.source_root.is_absolute())
    {
        return Result<Action>::failure(
            {ErrorCode::Unavailable, "The staged dependency sourceRoot must be absolute"});
    }

    auto resolved = detail::resolve_preparation_path(payload.source_root, relative);
    if (auto *error = resolved.error_if())
    {
        return Result<Action>::failure(std::move(*error));
    }

    auto &source = *resolved.value_if();
    if (artifacts::contains_path(source, destination) || artifacts::contains_path(destination, source))
    {
        return Result<Action>::failure(
            {ErrorCode::Unavailable, "The staged dependency and destination overlap"});
    }

    auto identity = detail::staged_source_identity(source, stop);
    if (auto *error = identity.error_if())
    {
        return Result<Action>::failure(std::move(*error));
    }

    auto inspection = observe_custom_installation(source, id.kind);
    if (auto *error = inspection.error_if())
    {
        return Result<Action>::failure(std::move(*error));
    }

    const auto &observed = *inspection.value_if();
    if (observed.state != environment::ObservationState::present || observed.version != version)
    {
        auto reason = "A matching staged dependency is unavailable. " + observed.detail;
        if (observed.version)
        {
            reason += " (staged version " + environment::version_text(*observed.version) + ")";
        }

        return Result<Action>::failure({ErrorCode::Unavailable, std::move(reason)});
    }

    return Result<Action>::success(Action{id, version, std::move(source), destination,
                                          Provider::StagedDirectory, std::move(*identity.value_if())});
}

std::string machine_recipe_issue(const MachineInstallRecipe &recipe, const MachineInstallScope &expected,
                                 const environment::VersionConstraint &required)
{
    const auto component = expected.component;
    constexpr auto vc_runtime_major = 14u;
    if (component == MachineComponent::NetFxSdk &&
        (recipe.version != netfx_developer_pack_version ||
         recipe.payload.sha256 != netfx_developer_pack_sha256 ||
         !std::ranges::equal(recipe.arguments, netfx_developer_pack_arguments)))
    {
        return "Use the approved Microsoft .NET Framework 4.8 Developer Pack pin "
               "and unattended arguments for netfx_sdk";
    }

    const bool compatible_version =
        required.accepts(recipe.version) &&
        (component != MachineComponent::VcRuntime || recipe.version.major == vc_runtime_major);
    if (recipe.scope != expected || !compatible_version)
    {
        return "Use a compatible Win64 managed install recipe at revision " +
               std::to_string(managed_install_revision) + " for " + std::string(component_name(component)) +
               " with required version " +
               (component == MachineComponent::VcRuntime ? std::string("14.x")
                                                         : environment::version_text(required));
    }

    return {};
}
} // namespace

Result<fs::path> detail::resolve_preparation_path(const fs::path &root, const fs::path &relative)
{
    if (!root.is_absolute() || root != root.lexically_normal())
    {
        return Result<fs::path>::failure(
            {ErrorCode::Unavailable, "Use an existing absolute, normalized operator directory"});
    }

    auto generic = platform::generic_path_to_utf8(relative);
    if (auto *error = generic.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    auto resolved = artifacts::resolve_destination(root, root, *generic.value_if());
    if (auto *error = resolved.error_if())
    {
        return Result<fs::path>::failure({ErrorCode::Unavailable, std::move(error->message)});
    }

    return resolved;
}

Result<fs::path> detail::payload_file(const fs::path &file)
{
    auto name = platform::path_to_utf8(file.filename());
    if (auto *error = name.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    auto valid = artifacts::validate_path_component(*name.value_if());
    if (auto *error = valid.error_if())
    {
        return Result<fs::path>::failure({ErrorCode::Unavailable, std::move(error->message)});
    }

    const auto root = file.parent_path();
    auto parent = resolve_preparation_path(root, root);
    if (!parent)
    {
        return parent;
    }

    return Result<fs::path>::success(*parent.value_if() / file.filename());
}

Result<bool> detail::exists(const fs::path &path)
{
    std::error_code status;
    const auto entry = fs::symlink_status(path, status);
    if (status && status != std::errc::no_such_file_or_directory)
    {
        return Result<bool>::failure(
            {ErrorCode::IoFailure, "Cannot inspect provisioning path: " + status.message()});
    }

    return Result<bool>::success(fs::exists(entry));
}

Result<Action> detail::resolve(const environment::RequirementId &id, environment::Version version,
                               const fs::path &root, const Grants &grants, const Cancellation &stop)
{
    if (!supported(id))
    {
        return Result<Action>::failure(
            {ErrorCode::Unavailable, "No supported preparation for this requirement"});
    }

    const auto grant = grants.find(id);
    if (grant == grants.end() || grant->second.version != version)
    {
        return Result<Action>::failure(
            {ErrorCode::InvalidInput, "The operator profile does not authorize this preparation"});
    }

    auto relative_path = dependency_installation({}, id);
    if (auto *error = relative_path.error_if())
    {
        return Result<Action>::failure(std::move(*error));
    }

    const auto &relative = *relative_path.value_if();
    auto destination = detail::resolve_preparation_path(root, relative);
    if (auto *error = destination.error_if())
    {
        return Result<Action>::failure(std::move(*error));
    }

    auto approved = detail::require_local_ntfs(*destination.value_if());
    if (auto *error = approved.error_if())
    {
        return Result<Action>::failure(std::move(*error));
    }

    if (grant->second.payload.valueless_by_exception())
    {
        return Result<Action>::failure(
            {ErrorCode::InvalidState, "The operator payload grant has no provider"});
    }

    return std::visit(
        [&](const auto &payload) -> Result<Action> {
            using Source = std::decay_t<decltype(payload)>;
            if constexpr (std::is_same_v<Source, StagedDirectory>)
            {
                return resolve_staged(id, version, payload, relative, *destination.value_if(), stop);
            }
            else
            {
                return inspect_managed_payload(id, version, payload, root, *destination.value_if(), stop);
            }
        },
        grant->second.payload);
}

Result<Action> detail::revalidate_action(const Action &action, const fs::path &root, const Grants &grants,
                                         const Cancellation &stop, std::string_view changed)
{
    auto current = resolve(action.id, action.version, root, grants, stop);
    if (!current)
    {
        return current;
    }

    if (current.value_if()->provider != action.provider)
    {
        return Result<Action>::failure(
            {ErrorCode::InvalidInput, "The operator profile does not authorize the proposed provider"});
    }

    if (*current.value_if() != action)
    {
        return Result<Action>::failure({ErrorCode::DependencyFailure, std::string(changed)});
    }

    return current;
}

Preview preview(const environment::RequirementId &id, const environment::VersionConstraint &required,
                const fs::path &root, const Grants &grants)
{
    const auto version = required.minimum();
    if (!version || required.maximum() != version)
    {
        return Unavailable{Failure::Unavailable, "No supported preparation for this requirement"};
    }

    auto action = detail::resolve(id, *version, root, grants);
    if (auto *error = action.error_if())
    {
        return Unavailable{preparation_failure(error->code), std::move(error->message)};
    }

    std::error_code status;
    const auto destination = fs::symlink_status(action.value_if()->destination, status);
    if (status && status != std::errc::no_such_file_or_directory)
    {
        return Unavailable{Failure::Unavailable,
                           "Cannot inspect dependency destination: " + status.message()};
    }

    if (fs::exists(destination))
    {
        return Unavailable{Failure::Conflict, "The dependency destination already exists"};
    }

    return std::move(*action.value_if());
}

MachineInstallPreview detail::select_machine_install(MachineComponent component,
                                                     const environment::VersionConstraint &required,
                                                     const MachineInstallPolicy &policy)
{
    if (auto blocker = machine_install_host_blocker())
    {
        return std::move(*blocker);
    }

    constexpr auto platform = MachinePlatform::Win64;
    const MachineInstallScope expected{managed_install_revision, platform, component};
    Unavailable unavailable{Failure::Unavailable, "Add an operator managedInstall recipe for " +
                                                      std::string(component_name(component))};
    std::string compatible_recipes;
    const std::pair<const std::string, MachineInstallRecipe> *selected = nullptr;
    for (const auto &entry : policy.recipes)
    {
        const auto &[name, recipe] = entry;
        if (recipe.scope.component != component)
        {
            continue;
        }

        if (auto issue = machine_recipe_issue(recipe, expected, required); !issue.empty())
        {
            unavailable.reason = std::move(issue);
            continue;
        }

        if (!compatible_recipes.empty())
        {
            compatible_recipes += ", ";
        }

        compatible_recipes += name;
        const auto grant = policy.grants.find(name);
        if (grant == policy.grants.end() || grant->second != expected)
        {
            continue;
        }

        if (selected)
        {
            return Unavailable{Failure::Conflict, "Grant exactly one compatible managed install recipe for " +
                                                      std::string(component_name(component))};
        }

        selected = &entry;
    }

    if (!selected)
    {
        if (!compatible_recipes.empty())
        {
            return Unavailable{Failure::Denied,
                               "Add a matching managedInstall grant for revision " +
                                   std::to_string(managed_install_revision) + ", Win64, component " +
                                   std::string(component_name(component)) + " and one compatible recipe (" +
                                   compatible_recipes + ')'};
        }

        return unavailable;
    }

    const auto &name = selected->first;
    const auto &recipe = selected->second;
    const auto unavailable_payload = [&name](dh::Error &error) {
        return Unavailable{Failure::Unavailable, "Cannot verify the managed install payload for " + name +
                                                     ". Supply a readable absolute payload path. " +
                                                     std::move(error.message)};
    };
    auto source = payload_file(recipe.payload.file);
    if (auto *error = source.error_if())
    {
        return unavailable_payload(*error);
    }

    auto local = detail::require_local_ntfs(*source.value_if());
    if (auto *error = local.error_if())
    {
        return unavailable_payload(*error);
    }

    auto install = recipe;
    install.payload.file = std::move(*source.value_if());
    return MachineInstallAction{name, std::move(install), required};
}

Result<std::optional<platform::WindowsExecutable>> detail::installer_format(const fs::path &path)
{
    if (path.extension() != L".exe")
    {
        return Result<std::optional<platform::WindowsExecutable>>::success();
    }

    return platform::windows_executable(path);
}

MachineInstallPreview preview_machine_install(MachineComponent component,
                                              const environment::VersionConstraint &required,
                                              const MachineInstallPolicy &policy)
{
    auto selected = detail::select_machine_install(component, required, policy);
    if (const auto *action = std::get_if<MachineInstallAction>(&selected))
    {
        const auto &source = action->install.payload.file;
        const auto unavailable = [action](const dh::Error &error) {
            return Unavailable{Failure::Unavailable, "Cannot verify the managed install payload for " +
                                                         action->recipe + ". " + error.message};
        };
        auto evidence = detail::verified_file(source, {});
        if (auto *error = evidence.error_if())
        {
            return unavailable(*error);
        }

        if (evidence.value_if()->sha256 != action->install.payload.sha256)
        {
            return Unavailable{Failure::Integrity,
                               "Managed install payload SHA-256 does not match the operator pin for " +
                                   action->recipe};
        }

        auto format = detail::installer_format(source);
        if (auto *error = format.error_if())
        {
            return unavailable(*error);
        }

        if (!*format.value_if())
        {
            return Unavailable{Failure::Unavailable,
                               "Use a Win64-compatible .exe payload for " + action->recipe};
        }

        const auto &layout_pin = action->install.layout_sha256;
        if (!layout_pin.empty())
        {
            auto layout = detail::machine_layout_identity(source.parent_path());
            if (auto *error = layout.error_if())
            {
                return unavailable(*error);
            }

            if (*layout.value_if() != layout_pin)
            {
                return Unavailable{Failure::Integrity,
                                   "Managed installer layout SHA-256 does not match the operator pin for " +
                                       action->recipe};
            }
        }
    }

    return selected;
}

} // namespace dh::provisioning
