#include <algorithm>
#include <environment/dependency_inspection.hpp>
#include <fstream>
#include <platform_contracts/effects.hpp>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/process.hpp>

namespace dh
{
namespace
{
namespace fs = std::filesystem;
using environment::Observation;
using environment::ObservationState;
using environment::RequirementKind;

Result<bool> has_payload(const fs::path &payload, std::string_view display, bool is_tool)
{
    std::error_code status;
    const auto info = fs::status(payload, status);
    if (status == std::errc::no_such_file_or_directory)
    {
        return Result<bool>::success(false);
    }

    if (!status && is_tool)
    {
        return Result<bool>::success(fs::is_regular_file(info));
    }

    if (!status && !fs::is_directory(info))
    {
        return Result<bool>::success(false);
    }

    const bool exists = !status && !fs::is_empty(payload, status);
    if (status)
    {
        return Result<bool>::failure(
            {ErrorCode::IoFailure, "Cannot inspect " + std::string(display) + ": " + status.message()});
    }

    return Result<bool>::success(exists);
}

Result<Observation> observe_manifest(const fs::path &manifest)
{
    auto display = platform::path_to_utf8(manifest);
    if (auto *error = display.error_if())
    {
        return Result<Observation>::failure(std::move(*error));
    }

    constexpr std::streamsize manifest_limit = 128;
    char buffer[manifest_limit]{};
    std::ifstream stream(manifest, std::ios::binary);
    stream.read(buffer, sizeof buffer);
    if (!stream.eof() || stream.bad())
    {
        return Result<Observation>::success(
            Observation{ObservationState::undetectable,
                        {},
                        "Provide readable numeric version metadata in " + *display.value_if()});
    }

    std::string_view text(buffer, static_cast<size_t>(stream.gcount()));
    const auto last = text.find_last_not_of(" \t\r\n");
    if (last != std::string_view::npos)
    {
        text = text.substr(0, last + 1);
        text.remove_prefix(text.find_first_not_of(" \t\r\n"));
        if (const auto version = environment::parse_version(text))
        {
            return Result<Observation>::success(
                Observation{ObservationState::present, version, "Worker metadata at " + *display.value_if()});
        }
    }

    return Result<Observation>::success(Observation{
        ObservationState::undetectable, {}, "Record one numeric version in " + *display.value_if()});
}
} // namespace

Result<fs::path> worker_dependency_root()
{
    auto root = platform::environment_value(dependency_root_variable);
    if (auto *error = root.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    return *root.value_if() ? platform::path_from_utf8(**root.value_if()) : Result<fs::path>::success();
}

Result<fs::path> dependency_installation(const fs::path &root, const environment::RequirementId &id)
{
    auto kind = environment::kind_name(id.kind);
    if (auto *error = kind.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    auto name = platform::path_from_utf8("id-" + id.name);
    if (auto *error = name.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    return Result<fs::path>::success(root / *kind.value_if() / *name.value_if());
}

fs::path custom_installation_payload(const fs::path &installation, RequirementKind kind)
{
    return installation / (kind == RequirementKind::tool
                               ? "bin/tool" + std::string(platform::executable_suffix())
                               : "include");
}

Observation observe_custom_requirement(const fs::path &root, const environment::RequirementId &id)
{
    if (!root.is_absolute())
    {
        return {ObservationState::undetectable,
                {},
                "Set " + std::string(dependency_root_variable) +
                    " to an absolute worker dependency directory"};
    }

    auto path = dependency_installation(root, id);
    if (auto *error = path.error_if())
    {
        return {ObservationState::undetectable, {}, std::move(error->message)};
    }

    auto inspected = observe_custom_installation(*path.value_if(), id.kind);
    if (auto *error = inspected.error_if())
    {
        return {ObservationState::undetectable, {}, std::move(error->message)};
    }

    return std::move(*inspected.value_if());
}

Result<Observation> observe_custom_installation(const fs::path &installation, RequirementKind kind)
{
    const bool is_tool = kind == RequirementKind::tool;
    const auto payload = custom_installation_payload(installation, kind);
    auto display = platform::path_to_utf8(payload);
    if (auto *error = display.error_if())
    {
        return Result<Observation>::failure(std::move(*error));
    }

    auto present = has_payload(payload, *display.value_if(), is_tool);
    if (auto *error = present.error_if())
    {
        return Result<Observation>::failure(std::move(*error));
    }

    if (!*present.value_if())
    {
        return Result<Observation>::success(
            Observation{ObservationState::missing, {}, "Provide " + *display.value_if()});
    }

    if (is_tool)
    {
        std::ifstream file(payload, std::ios::binary);
        if (!file)
        {
            return Result<Observation>::failure({ErrorCode::IoFailure, "Cannot read " + *display.value_if()});
        }

        auto executable = platform::executable_file(payload);
        if (auto *error = executable.error_if())
        {
            return Result<Observation>::failure(std::move(*error));
        }

        if (!*executable.value_if())
        {
            auto format = platform::windows_executable(payload);
            if (auto *error = format.error_if())
            {
                return Result<Observation>::failure(std::move(*error));
            }

            if (!*format.value_if())
            {
                return Result<Observation>::success(Observation{
                    ObservationState::undetectable, {}, "Provide an executable at " + *display.value_if()});
            }
        }
    }

    return observe_manifest(installation / "version.txt");
}
} // namespace dh

namespace dh::environment
{
namespace
{
Result<Readiness> record_readiness(ResolvedEnvironment requirements, const fs::path &worker_root,
                                   const ObserveEngineRequirement &observe_engine, Readiness evidence)
{
    for (const auto &[id, requirement] : requirements)
    {
        const bool from_engine = std::ranges::any_of(requirement.sources, [](const auto &source) {
            return source.recipe.name == engine_default_recipe;
        });
        if (!from_engine)
        {
            evidence.requirements.push_back(
                {id, inspect(requirement.versions, observe_custom_requirement(worker_root, id)), false});
        }
        else if (observe_engine)
        {
            auto observed = observe_engine(id, requirement.versions);
            if (auto *error = observed.error_if())
            {
                return Result<Readiness>::failure(std::move(*error));
            }

            if (auto &value = *observed.value_if())
            {
                evidence.requirements.push_back({id,
                                                 inspect(requirement.versions, std::move(value->observed)),
                                                 true, value->machine_component, value->scope});
            }
        }
        else
        {
            return Result<Readiness>::failure(
                {ErrorCode::InvalidState, "Missing engine requirement observer"});
        }
    }

    return Result<Readiness>::success(std::move(evidence));
}
} // namespace

Result<Readiness> inspect_readiness(std::vector<Recipe> catalog, std::string_view selected,
                                    const fs::path &worker_root, bool preview,
                                    const ResolveEngineRecipe &resolve_engine,
                                    const ObserveEngineRequirement &observe_engine)
{
    const RecipeId recipe{std::string(selected)};
    catalog.push_back({RecipeId{std::string(engine_default_recipe)}, {}, {}, {}, {}});
    auto resolution = require_resolved(resolve(catalog, std::span(&recipe, 1)));
    if (auto *error = resolution.error_if())
    {
        return Result<Readiness>::failure(std::move(*error));
    }

    Readiness evidence;
    catalog.pop_back();
    if (resolve_engine && uses_engine_environment(catalog, selected))
    {
        auto engine = resolve_engine(catalog);
        if (auto *error = engine.error_if())
        {
            if (!preview)
            {
                return Result<Readiness>::failure(std::move(*error));
            }

            evidence.unresolved_recipe = std::move(error->message);
        }
        else
        {
            auto actual = require_resolved(std::move(engine.value_if()->requirements));
            if (auto *resolution_error = actual.error_if())
            {
                return Result<Readiness>::failure(std::move(*resolution_error));
            }

            evidence.recipe_version = engine.value_if()->version;
            return record_readiness(std::move(*actual.value_if()), worker_root, observe_engine,
                                    std::move(evidence));
        }
    }

    return record_readiness(std::move(*resolution.value_if()), worker_root, observe_engine,
                            std::move(evidence));
}
} // namespace dh::environment
