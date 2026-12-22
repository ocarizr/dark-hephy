#include "darkhephy/artifacts/artifacts.hpp"
#include "darkhephy/environment/dependency_inspection.hpp"
#include "darkhephy/platform_contracts/legacy/paths.hpp"
#include "provisioning_detail.hpp"
#include <algorithm>
#include <darkhephy/platform_contracts/effects.hpp>
#include <iterator>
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

Action resolve_staged(const environment::RequirementId &id, environment::Version version,
                      const StagedDirectory &payload, const fs::path &relative, const fs::path &destination,
                      const Cancellation &stop)
{
    if (!payload.source_root.is_absolute())
    {
        throw Error(Failure::Unavailable, "The staged dependency sourceRoot must be absolute");
    }

    auto source = detail::resolve_preparation_path(payload.source_root, relative);
    if (artifacts::contains_path(source, destination) || artifacts::contains_path(destination, source))
    {
        throw Error(Failure::Unavailable, "The staged dependency and destination overlap");
    }

    auto identity = detail::staged_source_identity(source, stop);
    const auto observed = observe_custom_installation(source, id.kind);
    if (observed.state != environment::ObservationState::present || observed.version != version)
    {
        auto reason = "A matching staged dependency is unavailable. " + observed.detail;
        if (observed.version)
        {
            reason += " (staged version " + environment::version_text(*observed.version) + ")";
        }

        throw Error(Failure::Unavailable, std::move(reason));
    }

    return {id, version, std::move(source), destination, Provider::StagedDirectory, std::move(identity)};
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

fs::path detail::resolve_preparation_path(const fs::path &root, const fs::path &relative)
{
    if (!root.is_absolute() || root != root.lexically_normal())
    {
        throw Error(Failure::Unavailable, "Use an existing absolute, normalized operator directory");
    }

    const auto generic = relative.generic_u8string();
    return artifacts::resolve_destination(root, root, std::string(generic.begin(), generic.end()));
}

fs::path detail::payload_file(const fs::path &file)
{
    artifacts::validate_path_component(path_utf8(file.filename()));
    const auto root = file.parent_path();
    const auto parent = resolve_preparation_path(root, root);
    return parent / file.filename();
}

bool detail::exists(const fs::path &path)
{
    return fs::exists(fs::symlink_status(path));
}

Action detail::resolve(const environment::RequirementId &id, environment::Version version,
                       const fs::path &root, const Grants &grants, const Cancellation &stop)
{
    if (!supported(id))
    {
        throw Error(Failure::Unavailable, "No supported preparation for this requirement");
    }

    const auto grant = grants.find(id);
    if (grant == grants.end() || grant->second.version != version)
    {
        throw Error(Failure::Denied, "The operator profile does not authorize this preparation");
    }

    const auto relative = dependency_installation({}, id);
    auto destination = detail::resolve_preparation_path(root, relative);
    detail::require_local_ntfs(destination);

    return std::visit(
        [&](const auto &payload) -> Action {
            using Source = std::decay_t<decltype(payload)>;
            if constexpr (std::is_same_v<Source, StagedDirectory>)
            {
                return resolve_staged(id, version, payload, relative, destination, stop);
            }
            else
            {
                return inspect_managed_payload(id, version, payload, root, destination, stop);
            }
        },
        grant->second.payload);
}

Preview preview(const environment::RequirementId &id, const environment::VersionConstraint &required,
                const fs::path &root, const Grants &grants)
{
    const auto version = required.minimum();
    if (!version || required.maximum() != version)
    {
        return Unavailable{Failure::Unavailable, "No supported preparation for this requirement"};
    }

    try
    {
        auto action = detail::resolve(id, *version, root, grants);
        if (detail::exists(action.destination))
        {
            return Unavailable{Failure::Conflict, "The dependency destination already exists"};
        }

        return action;
    }
    catch (const Error &error)
    {
        return Unavailable{error.failure, error.what()};
    }
    catch (const std::exception &error)
    {
        return Unavailable{Failure::Unavailable, error.what()};
    }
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

    const auto &[name, recipe] = *selected;
    try
    {
        auto source = payload_file(recipe.payload.file);
        detail::require_local_ntfs(source);
        auto install = recipe;
        install.payload.file = std::move(source);
        return MachineInstallAction{name, std::move(install), required};
    }
    catch (const std::exception &error)
    {
        return Unavailable{Failure::Unavailable, "Cannot verify the managed install payload for " + name +
                                                     ". Supply a readable absolute payload path. " +
                                                     error.what()};
    }
}

MachineInstallPreview preview_machine_install(MachineComponent component,
                                              const environment::VersionConstraint &required,
                                              const MachineInstallPolicy &policy)
{
    auto selected = detail::select_machine_install(component, required, policy);
    if (const auto *action = std::get_if<MachineInstallAction>(&selected))
    {
        const auto &source = action->install.payload.file;
        try
        {
            if (artifacts::measure(source).sha256 != action->install.payload.sha256)
            {
                return Unavailable{Failure::Integrity,
                                   "Managed install payload SHA-256 does not match the operator pin for " +
                                       action->recipe};
            }

            if (source.extension() != L".exe" || !platform::windows_executable(source))
            {
                return Unavailable{Failure::Unavailable,
                                   "Use a Win64-compatible .exe payload for " + action->recipe};
            }

            const auto &layout_pin = action->install.layout_sha256;
            if (!layout_pin.empty() && detail::machine_layout_identity(source.parent_path()) != layout_pin)
            {
                return Unavailable{Failure::Integrity,
                                   "Managed installer layout SHA-256 does not match the operator pin for " +
                                       action->recipe};
            }
        }
        catch (const std::exception &error)
        {
            return Unavailable{Failure::Unavailable, "Cannot verify the managed install payload for " +
                                                         action->recipe + ". " + error.what()};
        }
    }

    return selected;
}

} // namespace dh::provisioning
