#include "workflow.hpp"
#include "paths.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>
#include <utility>

namespace dh
{
namespace
{
std::vector<Step> workflow_steps(const Definition &file, std::string_view name)
{
    if (name == preflight_workflow)
    {
        return {{Operation::BuildEditor}, {Operation::Validate}, {Operation::Test}};
    }

    for (const auto &operation : operations)
    {
        if (operation.spelling == name && name != build_workflow &&
            std::ranges::find(builtin_workflows, name) != std::end(builtin_workflows))
        {
            return {{operation.operation}};
        }
    }

    if (auto entry = file.pipelines.find(name); entry != file.pipelines.end())
    {
        return entry->second.steps;
    }

    if (name == build_workflow)
    {
        return {{Operation::Build}};
    }

    throw std::invalid_argument("Unknown workflow: " + std::string(name));
}

struct SymbolKind
{
    std::string_view name;
    std::string_view plural;
    std::string_view reference_type;
};

constexpr SymbolKind scene_kind{"scene", "scenes", "a scene reference"};
constexpr SymbolKind store_kind{"store", "stores", "a store reference"};
constexpr SymbolKind environment_kind{"environment", "environments", "an environment reference"};
constexpr SymbolKind content_policy_kind{content::policy_keyword, "content policies",
                                         content::policy_reference_type};
constexpr std::string_view pipeline_kind = "pipeline";

[[noreturn]] void fail_reference(const Definition &file, const SymbolKind &expected, std::string_view name,
                                 SourceLocation source, const auto &candidates)
{
    const bool engine_default = name == engine_default_environment;
    const std::pair<std::string_view, bool> matches[]{
        {scene_kind.name, file.engine.scenes.contains(name)},
        {store_kind.name, file.stores.contains(name)},
        {environment_kind.name, engine_default || file.environments.contains(name)},
        {pipeline_kind, file.pipelines.contains(name)},
        {content_policy_kind.name, file.content_policies.contains(name)},
    };
    std::string kinds;
    for (const auto &[kind, found] : matches)
    {
        if (found)
        {
            if (!kinds.empty())
            {
                kinds += ", ";
            }

            kinds += kind;
        }
    }

    auto message = kinds.empty()
                       ? "unknown " + std::string(expected.name) + " '" + std::string(name) + "'"
                       : "expected " + std::string(expected.reference_type) + ", but '" + std::string(name) +
                             (engine_default ? "' is a built-in " : "' is declared as ") + kinds;
    const bool include_default = expected.name == environment_kind.name;
    if (include_default || !candidates.empty())
    {
        message += "; available ";
        message += expected.plural;
        message += ':';
        std::string_view separator = " @";
        if (include_default)
        {
            message += separator;
            message += engine_default_environment;
            separator = ", @";
        }

        for (const auto &candidate : candidates)
        {
            message += separator;
            message += candidate.first;
            separator = ", @";
        }
    }

    throw std::invalid_argument(at_source(source, message));
}

std::string_view bind_pipeline_environment(const Definition &file, const Pipeline &pipeline)
{
    if (pipeline.environment && unbound(pipeline.environment->source))
    {
        return engine_default_environment;
    }

    const auto selected = pipeline.selected_environment();
    if (selected != engine_default_environment && !file.environments.contains(selected))
    {
        const auto source = pipeline.environment->source;
        if (file.edition == DefinitionEdition::Format2)
        {
            fail_reference(file, environment_kind, selected, source, file.environments);
        }

        throw std::invalid_argument(at_source(source, "unknown environment '" + std::string(selected) + "'"));
    }

    return selected;
}

std::vector<environment::Recipe> offline_environment_recipes(const Definition &file)
{
    auto catalog = environment_recipes(file);
    for (auto &recipe : catalog)
    {
        // Offline binding leaves the engine-supplied parent for the adapter to resolve.
        if (recipe.parent && recipe.parent->name == engine_default_environment)
        {
            recipe.parent.reset();
        }
    }

    return catalog;
}

void validate_environment_recipe(const Definition &file, std::span<const environment::Recipe> catalog,
                                 const environment::RecipeId &id)
{
    const auto result = environment::resolve(catalog, std::span(&id, 1));
    if (const auto *reference = std::get_if<environment::RecipeConflict>(&result))
    {
        // Duplicate names are rejected by the parser and cannot enter the definition map.
        const auto &path = reference->path;
        const auto &parent = *file.environments.at(path.at(path.size() - 2).name).parent;
        if (reference->issue == environment::RecipeIssue::missing)
        {
            if (file.edition == DefinitionEdition::Format2)
            {
                fail_reference(file, environment_kind, parent.value.name, parent.source, file.environments);
            }

            throw std::invalid_argument(
                at_source(parent.source, "unknown parent environment '" + parent.value.name + "'"));
        }

        const auto start =
            file.edition == DefinitionEdition::Format2 ? std::ranges::find(path, path.back()) : path.begin();
        std::string message = "environment inheritance cycle: " + start->name;
        for (auto node = start + 1; node != path.end(); ++node)
        {
            message += " -> " + node->name;
        }

        throw std::invalid_argument(at_source(parent.source, message));
    }

    if (const auto *conflict = std::get_if<environment::VersionConflict>(&result))
    {
        const auto *inherited = &conflict->first.recipe.name;
        const auto *local = &conflict->second.recipe.name;
        if (file.edition == DefinitionEdition::Format2)
        {
            // Resolver witnesses are ordered by recipe ID. The first witness on the selected
            // recipe's parent chain is the local declaration.
            auto descendant = id.name;
            while (descendant != *inherited && descendant != *local)
            {
                descendant = file.environments.at(descendant).parent->value.name;
            }

            if (descendant == *inherited)
            {
                std::swap(inherited, local);
            }
        }

        const auto &requirement = file.environments.at(*local).requirements.at(conflict->id);
        const auto message = std::string("conflicting versions for ") +
                             std::string(environment::kind_name(conflict->id.kind)) + " '" +
                             conflict->id.name + "' in environments '" + *inherited + "' and '" + *local +
                             "'";
        throw std::invalid_argument(at_source(requirement.version.source, message));
    }
}

Capability operation_capability(Operation operation)
{
    switch (operation)
    {
    case Operation::BuildEditor:
    case Operation::EditorBundle:
        return Capability::EditorBuild;
    case Operation::Validate:
        return Capability::AssetValidation;
    case Operation::Test:
        return Capability::AutomationTests;
    case Operation::Package:
        return Capability::Packaging;
    case Operation::Build:
        return Capability::Compilation;
    case Operation::Publish:
    case Operation::Setup:
    case Operation::UgsUpdate:
    case Operation::ConsumeSecret:
        break;
    }

    throw std::logic_error("Unknown operation");
}

struct CapabilityRequirement
{
    Capability capability;
    SourceLocation source{};
};

std::vector<CapabilityRequirement> step_capabilities(const Step &step)
{
    if (step.operation == Operation::Setup || step.operation == Operation::Publish ||
        step.operation == Operation::ConsumeSecret || step.operation == Operation::UgsUpdate)
    {
        return {};
    }

    std::vector<CapabilityRequirement> result{{operation_capability(step.operation)}};
    if (step.package.scenes)
    {
        result.push_back({Capability::PackageSceneSelection, step.package.scenes->source});
    }

    if (step.package.boot)
    {
        result.push_back({Capability::PackageBootScene, step.package.boot->source});
    }

    if (step.package.strict && step.package.strict->value)
    {
        result.push_back({Capability::StrictPackage, step.package.strict->source});
    }

    if (step.package.container && step.package.container->value != PackageContainer::Pak)
    {
        result.push_back({Capability::PackageIoStore, step.package.container->source});
    }

    return result;
}

ResolvedScene bind_scene(const Definition &file, const SceneReference &reference)
{
    const auto &engine = file.engine;
    const auto alias = engine.scenes.find(reference.value);
    if (alias == engine.scenes.end())
    {
        if (file.edition == DefinitionEdition::Format2)
        {
            fail_reference(file, scene_kind, reference.value, reference.source, engine.scenes);
        }

        std::string message = "unknown scene: " + reference.value + "; available scenes:";
        std::string_view separator = " ";
        for (const auto &scene : engine.scenes)
        {
            message += separator;
            message += scene.first;
            separator = ", ";
        }

        if (engine.scenes.empty())
        {
            message += " (none)";
        }

        throw std::invalid_argument(at_source(reference.source, message));
    }

    return {alias->first, alias->second.value, reference.source};
}

void validate_package_name(std::string_view name, SourceLocation source)
{
    try
    {
        artifacts::validate_logical_name(name);
    }
    catch (const std::invalid_argument &error)
    {
        throw std::invalid_argument(at_source(source, "package.name: " + std::string(error.what())));
    }
}

template <typename Resolve> std::string render_package_name(const PackageName &name, const Resolve &resolve)
{
    std::string result;
    size_t start = 0;
    for (const auto &part : name.interpolations)
    {
        result.append(name.literal, start, part.literal_offset - start);
        result += resolve(part);
        start = part.literal_offset;
    }

    result.append(name.literal, start, std::string::npos);
    return result;
}

} // namespace

std::optional<std::string> build_context_value(BuildContextVariable key, std::string_view project,
                                               const build::Identity &identity,
                                               const PackageNamingEvidence &evidence)
{
    switch (key)
    {
    case BuildContextVariable::Project:
        return path_utf8(from_utf8(project).stem());
    case BuildContextVariable::Engine:
        return identity.engine == "unreal" ? "Unreal" : identity.engine;
    case BuildContextVariable::EngineVersion:
        return evidence.engine_version;
    case BuildContextVariable::Target:
        return identity.target ? identity.target : evidence.target;
    case BuildContextVariable::Role:
        return build::role_label(identity.role);
    case BuildContextVariable::Platform:
        return std::string(build::native_platform_name(identity.platform));
    case BuildContextVariable::Configuration:
        return std::string(build::configuration_label(identity.configuration));
    case BuildContextVariable::Revision:
        return evidence.source_revision;
    case BuildContextVariable::Changelist:
        return evidence.source_changelist ? std::optional(std::to_string(*evidence.source_changelist))
                                          : std::nullopt;
    }

    throw std::logic_error("Unknown build-context variable");
}

namespace
{
void resolve_package_name(const Step &step, const EngineResource &engine, const ResolvedBuild &build,
                          const InspectPackageNaming &inspect, ResolvedPackageOptions &package)
{
    auto identity = build.identity(engine.provider);
    const auto parts = step.package.name
                           ? std::span<const ContextInterpolation>(step.package.name->value.interpolations)
                           : std::span<const ContextInterpolation>{};
    const auto evidence = inspect ? inspect(build, parts) : PackageNamingEvidence{};
    package.source_revision = evidence.source_revision;
    package.perforce_source = evidence.perforce_source;
    if (!step.package.name)
    {
        // Stock Unreal targets are shared across projects. Explicit target names keep their spelling.
        if (!build.specification.target && identity.target &&
            *identity.target == "Unreal" + build::role_label(identity.role))
        {
            identity.target.reset();
        }

        auto name = artifacts::default_logical_name(artifacts::GamePackage{identity.role},
                                                    {.project = engine.project, .build = identity});
        validate_package_name(name, step.source);
        package.name = std::move(name);
        return;
    }

    const auto &field = *step.package.name;
    if (unbound(field.source))
    {
        throw std::invalid_argument(at_source(field.source, "package.name requires a runtime input"));
    }

    auto name = render_package_name(field.value, [&](const ContextInterpolation &part) {
        if (auto value = build_context_value(part.key, engine.project, identity, evidence);
            value && !value->empty())
        {
            return std::move(*value);
        }

        const auto binding = std::ranges::find(build_context_bindings, part.key, &BuildContextBinding::key);
        const auto reason = evidence.perforce_source && !evidence.perforce_source->diagnostic.empty()
                                ? " (" + evidence.perforce_source->diagnostic + ")"
                            : part.key == BuildContextVariable::Changelist
                                ? " (no project source changelist evidence)"
                                : "";
        throw std::invalid_argument(at_source(part.source, "build-context variable '" +
                                                               std::string(binding->name) +
                                                               "' is unavailable for package.name" + reason));
    });
    validate_package_name(name, field.source);
    package.name = std::move(name);
}

ResolvedPackageOptions bind_package(const Definition &file, const PackageOptions &options)
{
    ResolvedPackageOptions result;
    result.content_policy = resolve_content_policy(file, options.content_policy);
    if (options.container)
    {
        if (!options.scenes)
        {
            throw std::invalid_argument(
                at_source(options.container->source, "container requires explicit scenes"));
        }

        result.container = options.container->value;
    }

    if (options.name)
    {
        const auto &name = *options.name;
        const auto shape = render_package_name(name.value, [](const ContextInterpolation &) { return "_"; });
        validate_package_name(shape, name.source);
    }

    if (options.scenes)
    {
        if (options.scenes->value.empty())
        {
            throw std::invalid_argument(at_source(options.scenes->source, "scene list must be nonempty"));
        }

        for (const auto &scene : options.scenes->value)
        {
            if (unbound(scene.source))
            {
                continue;
            }

            if (std::ranges::find(result.scenes, scene.value, &ResolvedScene::name) != result.scenes.end())
            {
                throw std::invalid_argument(at_source(scene.source, "duplicate scene: " + scene.value));
            }

            result.scenes.push_back(bind_scene(file, scene));
        }
    }

    if (bound(options.boot))
    {
        result.boot = bind_scene(file, *options.boot);
        const bool unresolved_scene =
            options.scenes && std::ranges::any_of(options.scenes->value,
                                                  [](const auto &scene) { return unbound(scene.source); });
        if (!unresolved_scene &&
            std::ranges::find(result.scenes, result.boot->name, &ResolvedScene::name) == result.scenes.end())
        {
            std::string message = "boot scene is outside the selected set: " + result.boot->name;
            message += "; selected scenes:";
            std::string_view separator = " ";
            for (const auto &scene : result.scenes)
            {
                message += separator;
                message += scene.name;
                separator = ", ";
            }

            if (result.scenes.empty())
            {
                message += " (none)";
            }

            throw std::invalid_argument(at_source(options.boot->source, message));
        }
    }

    if (bound(options.strict))
    {
        result.strict = options.strict->value;
        if (*result.strict && !options.scenes)
        {
            throw std::invalid_argument(
                at_source(options.strict->source, "strict = true requires explicit scenes"));
        }
    }

    if (options.archive)
    {
        if (!options.strict || (bound(options.strict) && !options.strict->value))
        {
            throw std::invalid_argument(
                at_source(options.archive->source, "archive = zip requires strict = true"));
        }

        result.archive = options.archive->value;
    }

    return result;
}

bool has_explicit_build_request(const Step &step)
{
    return step.operation == Operation::Build || step.build.role || step.build.configuration ||
           step.build.platform || step.build.target;
}

auto bind_publish_store(const Definition &file, const Step &step)
{
    if (!step.publish_to)
    {
        throw std::invalid_argument("publish requires a store reference");
    }

    const auto &to = *step.publish_to;
    const auto store = file.stores.find(to.value);
    if (!unbound(to.source) && store == file.stores.end())
    {
        if (file.edition == DefinitionEdition::Format2)
        {
            fail_reference(file, store_kind, to.value, to.source, file.stores);
        }

        throw std::invalid_argument(at_source(to.source, "unknown store: " + to.value));
    }

    return store;
}

void require_game_package_producer(const Step &publication, const Step *package)
{
    if (!package || !package->package.strict ||
        (bound(package->package.strict) && !package->package.strict->value))
    {
        throw std::invalid_argument(
            at_source(publication.publish_to->source,
                      "publish requires the nearest preceding package to use strict = true"));
    }
}

std::optional<artifacts::ArchivePublication> bind_archive_publication(const Step &step, const Step *package,
                                                                      const StoreResource *store)
{
    if (step.publish_archive)
    {
        if (!package || !package->package.archive)
        {
            throw std::invalid_argument(
                at_source(step.publish_archive->source,
                          "archive publication requires archive = zip on the nearest preceding package"));
        }

        return store ? store->archive : artifacts::ArchivePublication{};
    }

    if (store && store->http)
    {
        throw std::invalid_argument(
            at_source(step.publish_to->source, "HTTP publication requires archive = zip"));
    }

    if (store && (store->archive != artifacts::ArchivePublication{} || store->credential))
    {
        throw std::invalid_argument(
            at_source(step.publish_to->source,
                      "directory transfer = move, latest = true or credential requires archive publication"));
    }

    return {};
}
} // namespace

build::Identity ResolvedBuild::identity(std::string_view engine) const
{
    return {std::string(engine),
            specification.role,
            specification.configuration,
            specification.platform,
            build::native_architecture(specification.platform),
            target};
}

std::vector<environment::Recipe> environment_recipes(const Definition &file)
{
    std::vector<environment::Recipe> catalog;
    catalog.reserve(file.environments.size());
    for (const auto &[name, declaration] : file.environments)
    {
        environment::Recipe recipe{{name}, {}, {}, {}, {}};
        if (bound(declaration.parent))
        {
            recipe.parent = declaration.parent->value;
        }

        for (const auto &[id, requirement] : declaration.requirements)
        {
            if (unbound(requirement.version.source))
            {
                continue;
            }

            recipe.requirements.push_back(
                {id, environment::VersionConstraint::exact(requirement.version.value)});
        }

        catalog.push_back(std::move(recipe));
    }

    return catalog;
}

std::string_view operation_name(Operation operation)
{
    const auto spec = std::ranges::find(operations, operation, &OperationSpec::operation);
    if (spec == std::end(operations))
    {
        throw std::logic_error("Unknown operation");
    }

    return spec->spelling;
}

std::string_view capability_name(Capability capability)
{
    switch (capability)
    {
    case Capability::EditorBuild:
        return "editor_build";
    case Capability::AssetValidation:
        return "asset_validation";
    case Capability::AutomationTests:
        return "automation_tests";
    case Capability::Compilation:
        return "compilation";
    case Capability::Packaging:
        return "packaging";
    case Capability::PackageSceneSelection:
        return "package_scene_selection";
    case Capability::PackageBootScene:
        return "package_boot_scene";
    case Capability::StrictPackage:
        return "strict_package";
    case Capability::PackageIoStore:
        return "package_iostore";
    case Capability::PackageContentPolicy:
        return "package_content_policy";
    }

    throw std::logic_error("Unknown capability");
}

std::string_view host_target_name(HostTarget target)
{
    switch (target)
    {
    case HostTarget::Windows:
        return "windows";
    case HostTarget::Linux:
        return "linux";
    case HostTarget::MacOS:
        return "macos";
    }

    throw std::logic_error("Unknown host target");
}

const EngineAdapter &resolve_adapter(std::span<const EngineAdapter> adapters, std::string_view provider,
                                     SourceLocation source)
{
    const auto adapter = std::ranges::find(adapters, provider, &EngineAdapter::provider);
    if (adapter == adapters.end())
    {
        throw std::invalid_argument(
            at_source(source, "Engine adapter unavailable: " + std::string(provider)));
    }

    return *adapter;
}

namespace
{
build::BuildSpecification bind_build_request(const Step &step, HostTarget host)
{
    const auto &request = step.build;
    build::BuildOptions options;
    if (step.operation == Operation::BuildEditor)
    {
        options.role = build::BuildRole::Editor;
    }

    if (bound(request.role))
    {
        options.role = request.role->value;
    }

    if (bound(request.configuration))
    {
        options.configuration = request.configuration->value;
    }

    if (bound(request.platform))
    {
        options.platform = request.platform->value;
    }

    if (bound(request.target))
    {
        options.target = request.target->value;
    }

    const bool packaging = step.operation == Operation::Package;
    const auto operation = packaging ? build::BuildOperation::Package : build::BuildOperation::Build;
    try
    {
        return build::resolve(operation, options, host);
    }
    catch (const std::invalid_argument &error)
    {
        auto source = step.source;
        if (bound(request.platform) &&
            request.platform->value != build::resolve(operation, {}, host).platform)
        {
            source = request.platform->source;
        }
        else if (packaging && bound(request.role))
        {
            source = request.role->source;
        }
        else if (bound(request.configuration))
        {
            source = request.configuration->source;
        }

        throw std::invalid_argument(at_source(source, error.what()));
    }
}

SecretBinding bind_secret(const Definition &file, const Located<std::string> &reference)
{
    const auto secret = file.secret_inputs.find(reference.value);
    if (secret == file.secret_inputs.end())
    {
        throw std::invalid_argument(
            at_source(reference.source, "unknown secret input '" + reference.value + "'"));
    }

    const auto store = file.secret_stores.find(secret->second.value);
    if (store == file.secret_stores.end())
    {
        throw std::invalid_argument(
            at_source(secret->second.source, "unknown secret store '" + secret->second.value + "'"));
    }

    return {secret->first, store->first, store->second.value};
}

SecretBinding bind_secret(const Definition &file, const Step &step)
{
    if (!step.secret_input)
    {
        throw std::invalid_argument("consume_secret requires an input reference");
    }

    return bind_secret(file, *step.secret_input);
}

size_t editor_bundle_build(const Definition &file, const std::vector<Step> &steps, size_t index,
                           HostTarget host)
{
    const auto &bundle = steps.at(index);
    const auto prior = std::span(steps).first(index);
    const auto producer = std::ranges::find_if(prior.rbegin(), prior.rend(), [](const auto &step) {
        return step.operation == Operation::Build || step.operation == Operation::BuildEditor ||
               step.operation == Operation::EditorBundle;
    });
    if (!bundle.editor_bundle || file.edition != DefinitionEdition::Format2 ||
        file.engine.provider != "unreal" || host != HostTarget::Windows || producer == prior.rend() ||
        producer->operation != Operation::Build || prior.front().operation == Operation::Setup)
    {
        throw std::invalid_argument(
            at_source(bundle.source, "UGS bundles require a preceding Windows Development Unreal Editor "
                                     "build without in-place setup"));
    }

    const auto variant = bind_build_request(*producer, host);
    if (variant.role != build::BuildRole::Editor ||
        variant.configuration != build::BuildConfiguration::Development)
    {
        throw std::invalid_argument(at_source(
            bundle.source, "UGS bundles require a preceding Windows Development Unreal Editor build"));
    }

    if (bundle.editor_bundle->name)
    {
        artifacts::validate_logical_name(bundle.editor_bundle->name->value);
    }

    return static_cast<size_t>(std::distance(producer, prior.rend()));
}

PerforcePublication bind_perforce_publication(const Definition &file, const std::vector<Step> &steps,
                                              size_t index, HostTarget host, const std::string &store_name)
{
    const auto &step = steps.at(index);
    if (host != HostTarget::Windows || file.edition != DefinitionEdition::Format2 || step.publish_archive ||
        index == 0)
    {
        throw std::invalid_argument(
            at_source(step.source, "Perforce publish requires a preceding verified UGS archive on Windows"));
    }

    const auto &producer = steps[index - 1];
    const auto &path = file.stores.at(store_name).path.value;
    if (producer.editor_bundle)
    {
        const auto name = producer.editor_bundle->name
                              ? producer.editor_bundle->name->value
                              : path_utf8(from_utf8(file.engine.project).stem()) + "-Editor";
        if (path.ends_with('/' + artifacts::zip_filename(name)))
        {
            return {store_name, path, index, {}};
        }
    }
    else if (producer.ugs_update && !path.ends_with(".zip"))
    {
        const auto destination = path + '/' + std::string(artifacts::ugs_zip_name(*producer.ugs_update));
        if (artifacts::valid_depot_path(destination))
        {
            return {store_name, destination, index, producer.ugs_update};
        }
    }

    throw std::invalid_argument(at_source(
        step.source, "Perforce store path does not match its preceding Editor ZIP or UGS update base"));
}

void validate_workflow_steps(const Definition &file, const std::vector<Step> &steps, HostTarget host)
{
    size_t package_step = 0;
    bool has_setup = false;
    std::set<std::string, std::less<>> consumed;
    for (size_t index = 0; index < steps.size(); ++index)
    {
        const auto &step = steps[index];
        if (step.operation == Operation::Build || step.operation == Operation::Package)
        {
            bind_build_request(step, host);
        }

        if (step.operation == Operation::Package)
        {
            bind_package(file, step.package);
            package_step = index + 1;
        }
        else if (step.operation == Operation::Publish)
        {
            const auto store = bind_publish_store(file, step);
            if (store != file.stores.end() && store->second.provider.value == artifacts::perforce_provider)
            {
                bind_perforce_publication(file, steps, index, host, store->first);
                continue;
            }

            const auto *package = package_step ? &steps[package_step - 1] : nullptr;
            require_game_package_producer(step, package);
            bind_archive_publication(step, package, store == file.stores.end() ? nullptr : &store->second);
        }
        else if (step.operation == Operation::UgsUpdate)
        {
            if (index != 0 || host != HostTarget::Windows || file.engine.provider != "unreal" ||
                !step.ugs_update || steps.size() > 2 ||
                (steps.size() == 2 &&
                 (steps.back().operation != Operation::Publish || !steps.back().publish_to ||
                  !file.stores.contains(steps.back().publish_to->value) ||
                  file.stores.at(steps.back().publish_to->value).provider.value !=
                      artifacts::perforce_provider)))
            {
                throw std::invalid_argument(
                    at_source(step.source, "ugs_update requires an independent Windows Unreal workflow with "
                                           "optional Perforce publication"));
            }
        }
        else if (step.operation == Operation::EditorBundle)
        {
            editor_bundle_build(file, steps, index, host);
        }
        else if (step.operation == Operation::ConsumeSecret)
        {
            const auto secret = bind_secret(file, step);
            if (!consumed.insert(secret.name).second)
            {
                throw std::invalid_argument(
                    at_source(step.source, "secret input may be consumed only once per workflow"));
            }
        }
        else if (step.operation == Operation::Setup)
        {
            if (has_setup)
            {
                throw std::invalid_argument(at_source(step.source, "setup may appear only once"));
            }

            if (index != 0)
            {
                throw std::invalid_argument(at_source(step.source, "setup must be the first operation"));
            }

            has_setup = true;
        }
    }
}
} // namespace

std::optional<ResolvedContentPolicy> resolve_content_policy(
    const Definition &file, const std::optional<ContentPolicyReference> &reference)
{
    if (!bound(reference))
    {
        return {};
    }

    const auto &name = reference->value.name;
    const auto policy = file.content_policies.find(name);
    if (policy == file.content_policies.end())
    {
        fail_reference(file, content_policy_kind, name, reference->source, file.content_policies);
    }

    return ResolvedContentPolicy{name, policy->second.value, reference->source};
}

void require_content_policy_scenes(const ResolvedContentPolicy &selection, bool has_scenes)
{
    if (!has_scenes)
    {
        throw std::invalid_argument(
            at_source(selection.source, "package uses content_policy @" + selection.name +
                                            "; content policy enforcement requires explicit scenes"));
    }
}

void require_content_policy_execution_supported(const Definition &file, std::string_view workflow)
{
    const auto pipeline = file.pipelines.find(workflow);
    if (pipeline == file.pipelines.end())
    {
        return;
    }

    for (const auto &step : pipeline->second.steps)
    {
        if (const auto policy = resolve_content_policy(file, step.package.content_policy))
        {
            require_content_policy_scenes(*policy, step.package.scenes.has_value());
        }
    }
}

void validate_bindings(const Definition &file, HostTarget host)
{
    for (const auto &[name, store] : file.stores)
    {
        if (store.provider.value != directory_provider && !store.http &&
            store.provider.value != artifacts::perforce_provider)
        {
            throw std::invalid_argument(
                at_source(store.provider.source,
                          "unsupported store provider for " + name + ": " + store.provider.value));
        }

        if (store.credential)
        {
            bind_secret(file, *store.credential);
        }

        if (store.http && store.http->authorization)
        {
            bind_secret(file, *store.http->authorization);
        }
    }

    const auto catalog = offline_environment_recipes(file);
    for (const auto &recipe : catalog)
    {
        validate_environment_recipe(file, catalog, recipe.id);
    }

    for (const auto &[name, pipeline] : file.pipelines)
    {
        bind_pipeline_environment(file, pipeline);
        validate_workflow_steps(file, pipeline.steps, host);
    }
}

ResolvedPlan::ResolvedPlan(std::string_view workflow, const EngineResource &engine, HostTarget host)
    : workflow_name(workflow), engine_resource(engine), build_host(host)
{
}

const std::string &ResolvedPlan::workflow() const
{
    return workflow_name;
}

const EngineResource &ResolvedPlan::engine() const
{
    return engine_resource;
}

HostTarget ResolvedPlan::host() const
{
    return build_host;
}

const std::vector<ResolvedStep> &ResolvedPlan::steps() const
{
    return resolved_steps;
}

const EnvironmentPlan &ResolvedPlan::environment() const
{
    return environment_plan;
}

WorkflowEnvironment ResolvedPlan::environment_selection() const
{
    WorkflowEnvironment result{environment_plan.recipe,
                               {},
                               !steps().empty() && steps().front().operation == Operation::Setup,
                               host(),
                               steps()};
    for (const auto &step : steps())
    {
        for (const auto capability : step.required_capabilities)
        {
            if (std::ranges::find(result.capabilities, capability) == result.capabilities.end())
            {
                result.capabilities.push_back(capability);
            }
        }
    }

    return result;
}

std::string_view status_name(EnvironmentPlanStatus status)
{
    switch (status)
    {
    case EnvironmentPlanStatus::Uninspected:
        return "uninspected";
    case EnvironmentPlanStatus::Ready:
        return "ready";
    case EnvironmentPlanStatus::Preparable:
        return "preparable";
    case EnvironmentPlanStatus::Blocked:
        return "blocked";
    case EnvironmentPlanStatus::Unknown:
        return "unknown";
    }

    throw std::logic_error("Unknown environment plan status");
}

std::string_view disposition_name(DependencyDisposition disposition)
{
    switch (disposition)
    {
    case DependencyDisposition::Reused:
        return "reused";
    case DependencyDisposition::Preparable:
        return "preparable";
    case DependencyDisposition::Blocked:
        return "blocked";
    case DependencyDisposition::Denied:
        return "denied";
    case DependencyDisposition::Unknown:
        return "unknown";
    }

    throw std::logic_error("Unknown dependency disposition");
}

namespace
{
void plan_dependencies(EnvironmentPlan &result, const WorkflowEnvironment &selected,
                       EnvironmentInspection evidence, const PlanningOptions &options)
{
    const bool unresolved = !evidence.unresolved_recipe.empty();
    bool unknown = unresolved;
    bool blocked = !evidence.checkout_blocker.empty();
    result.reason = unresolved ? std::move(evidence.unresolved_recipe) : std::move(evidence.checkout_blocker);
    result.recipe_version = evidence.recipe_version;
    if (selected.setup)
    {
        result.engine_setup = std::move(evidence.engine_setup);
    }

    std::ranges::sort(evidence.requirements, {}, &DependencyInspection::id);
    for (auto &dependency : evidence.requirements)
    {
        PlannedDependency entry{std::move(dependency), DependencyDisposition::Blocked, {}};
        switch (entry.dependency.inspection.state)
        {
        case environment::InspectionState::satisfied:
            entry.disposition = DependencyDisposition::Reused;
            break;
        case environment::InspectionState::undetectable:
            entry.disposition = DependencyDisposition::Unknown;
            if (entry.dependency.scope != DependencyScope::Worker)
            {
                entry.reason = "Establish the prerequisite state and rerun doctor before attempting setup";
            }

            break;
        case environment::InspectionState::incompatible:
            entry.reason = "The installed version needs manual correction";
            break;
        case environment::InspectionState::missing:
            if (!selected.setup)
            {
                entry.reason = "The workflow has no setup step";
            }
            else if (unresolved)
            {
                entry.reason = "Resolve the selected recipe before planning preparation";
            }
            else if (entry.dependency.machine_component && options.find_machine_installation)
            {
                auto preparation = options.find_machine_installation(*entry.dependency.machine_component,
                                                                     entry.dependency.inspection.required);
                if (auto *action = std::get_if<provisioning::MachineInstallAction>(&preparation))
                {
                    result.machine_installs.push_back(std::move(*action));
                    entry.disposition = DependencyDisposition::Preparable;
                    entry.reason = "The operator grant and verified payload cover this requirement";
                }
                else
                {
                    auto &unavailable = std::get<provisioning::Unavailable>(preparation);
                    entry.disposition = unavailable.failure == provisioning::Failure::Denied
                                            ? DependencyDisposition::Denied
                                            : DependencyDisposition::Blocked;
                    entry.reason = std::move(unavailable.reason);
                }
            }
            else if (entry.dependency.scope == DependencyScope::Checkout)
            {
                if (std::ranges::any_of(result.engine_setup, [&](const EngineSetupAction &action) {
                        return action.name == entry.dependency.id.name ||
                               std::ranges::find(action.provides, entry.dependency.id.name) !=
                                   action.provides.end();
                    }))
                {
                    entry.disposition = DependencyDisposition::Preparable;
                    entry.reason = "The source checkout setup action covers this prerequisite";
                }
                else
                {
                    entry.reason = "Restore the checkout prerequisite using the reported corrective action";
                }
            }
            else if (options.find_preparation)
            {
                auto preparation = options.find_preparation(entry.dependency);
                if (auto *action = std::get_if<provisioning::Action>(&preparation))
                {
                    result.actions.push_back(std::move(*action));
                    entry.disposition = DependencyDisposition::Preparable;
                    entry.reason = "The operator authorized preparation of this exact dependency";
                }
                else
                {
                    auto &unavailable = std::get<provisioning::Unavailable>(preparation);
                    entry.disposition = unavailable.failure == provisioning::Failure::Denied
                                            ? DependencyDisposition::Denied
                                            : DependencyDisposition::Blocked;
                    entry.reason = std::move(unavailable.reason);
                }
            }
            else
            {
                entry.reason = "No supported preparation is available";
            }

            break;
        }

        unknown |= entry.disposition == DependencyDisposition::Unknown;
        blocked |= entry.disposition == DependencyDisposition::Blocked ||
                   entry.disposition == DependencyDisposition::Denied;
        result.requirements.push_back(std::move(entry));
    }

    if (blocked)
    {
        result.status = EnvironmentPlanStatus::Blocked;
    }
    else if (unknown)
    {
        result.status = EnvironmentPlanStatus::Unknown;
    }
    else
    {
        result.status =
            result.actions.empty() && result.engine_setup.empty() && result.machine_installs.empty()
                ? EnvironmentPlanStatus::Ready
                : EnvironmentPlanStatus::Preparable;
    }
}
} // namespace

ResolvedPlan plan(const Definition &file, std::string_view name, std::span<const EngineAdapter> adapters,
                  HostTarget host, const PlanningOptions &options)
{
    if (file.has_unbound_inputs)
    {
        throw std::invalid_argument("Planning requires bound public inputs");
    }

    const auto &adapter = resolve_adapter(adapters, file.engine.provider, file.engine.provider_source);
    const auto steps = workflow_steps(file, name);
    ResolvedPlan result(name, file.engine, host);
    result.environment_plan.recipe = engine_default_environment;
    if (options.scope == PlanningScope::Definition)
    {
        validate_bindings(file, host);
    }
    else
    {
        validate_workflow_steps(file, steps, host);
    }

    if (const auto pipeline = file.pipelines.find(name); pipeline != file.pipelines.end())
    {
        const auto recipe = bind_pipeline_environment(file, pipeline->second);
        if (options.scope == PlanningScope::Workflow && file.edition == DefinitionEdition::Format2 &&
            recipe != engine_default_environment)
        {
            validate_environment_recipe(file, offline_environment_recipes(file), {std::string(recipe)});
        }

        result.environment_plan.recipe = recipe;
    }

    size_t package_step = 0;
    for (const auto &step : steps)
    {
        ResolvedStep resolved{step.operation, {}};
        std::string missing;
        const auto require = [&](Capability capability, SourceLocation source = {}) {
            resolved.required_capabilities.push_back(capability);
            if (std::ranges::find(adapter.capabilities, capability) == adapter.capabilities.end())
            {
                if (!missing.empty())
                {
                    missing += '\n';
                }

                missing +=
                    at_source(source, "Engine provider " + std::string(adapter.provider) +
                                          " cannot perform " + std::string(operation_name(step.operation)) +
                                          ": missing capability " + std::string(capability_name(capability)));
            }
        };
        resolved.ugs_update = step.ugs_update;
        if (step.operation == Operation::Publish)
        {
            const auto store = bind_publish_store(file, step);
            if (store->second.provider.value == artifacts::perforce_provider)
            {
                resolved.perforce_publish =
                    bind_perforce_publication(file, steps, result.resolved_steps.size(), host, store->first);
                result.resolved_steps.push_back(std::move(resolved));
                continue;
            }

            require_game_package_producer(step, package_step ? &steps[package_step - 1] : nullptr);
            const auto &producer = result.resolved_steps.at(package_step - 1);
            if (producer.package.strict != true)
            {
                throw std::invalid_argument(
                    at_source(step.publish_to->source,
                              "publish requires the nearest preceding package to use strict = true"));
            }

            auto identity = producer.build.value().identity(adapter.provider);
            resolved.publish =
                PublishEffect{{store->first, artifacts::GamePackage{identity.role}, std::move(identity),
                               producer.package.name,
                               bind_archive_publication(step, &steps[package_step - 1], &store->second)},
                              store->second.path.value,
                              package_step};
            if (store->second.http)
            {
                resolved.publish->http = true;
                if (store->second.http->authorization)
                {
                    resolved.publish->credential = bind_secret(file, *store->second.http->authorization);
                }
            }

            if (store->second.credential)
            {
                resolved.publish->credential = bind_secret(file, *store->second.credential);
            }
        }

        if (step.operation == Operation::ConsumeSecret)
        {
            resolved.secret = bind_secret(file, step);
        }

        for (const auto &[capability, source] : step_capabilities(step))
        {
            require(capability, source);
        }

        if (step.operation == Operation::Package)
        {
            package_step = result.resolved_steps.size() + 1;
            resolved.package = bind_package(file, step.package);
            const auto &policy = resolved.package.content_policy;
            if (policy && !resolved.package.scenes.empty())
            {
                require(Capability::PackageContentPolicy, policy->source);
            }
        }

        if (!missing.empty())
        {
            throw std::invalid_argument(missing);
        }

        if (step.operation == Operation::Build || step.operation == Operation::BuildEditor ||
            step.operation == Operation::Package)
        {
            resolved.build = ResolvedBuild{bind_build_request(step, host)};
            if (has_explicit_build_request(step))
            {
                if (!options.qualify_build)
                {
                    throw std::invalid_argument(
                        at_source(step.source, "Build target qualification is unavailable"));
                }

                try
                {
                    resolved.build->target =
                        options.qualify_build(resolved.build->specification, resolved.package);
                    const auto &requested = resolved.build->specification.target;
                    if (requested && requested != resolved.build->target)
                    {
                        throw std::invalid_argument(
                            "The resolved build target differs from the explicit name");
                    }
                }
                catch (const std::invalid_argument &error)
                {
                    throw std::invalid_argument(at_source(step.source, error.what()));
                }
            }
        }

        if (step.operation == Operation::Package && file.edition == DefinitionEdition::Format2)
        {
            resolve_package_name(step, file.engine, *resolved.build, options.inspect_package_naming,
                                 resolved.package);
        }

        if (step.operation == Operation::EditorBundle)
        {
            const auto ordinal = editor_bundle_build(file, steps, result.resolved_steps.size(), host);
            if (!result.resolved_steps.at(ordinal - 1).build->target)
            {
                throw std::invalid_argument(
                    at_source(step.source, "UGS editor target qualification is unavailable"));
            }

            const auto bundle_name = step.editor_bundle->name
                                         ? step.editor_bundle->name->value
                                         : path_utf8(from_utf8(file.engine.project).stem()) + "-Editor";
            artifacts::validate_logical_name(bundle_name);
            const auto game = build::resolve(build::BuildOperation::Build, {}, host);
            resolved.editor_bundle =
                ResolvedEditorBundle{bundle_name, ordinal, options.qualify_build(game, {})};
            if (!build::valid_target_name(*resolved.editor_bundle->game_target))
            {
                throw std::invalid_argument(
                    at_source(step.source, "UGS game target qualification is unavailable"));
            }

            if (options.inspect_editor_source)
            {
                resolved.editor_bundle->source = options.inspect_editor_source();
                result.resolved_steps.at(ordinal - 1).build->editor_code_changelist =
                    resolved.editor_bundle->source->code_change;
            }
        }

        result.resolved_steps.push_back(std::move(resolved));
    }

    if (options.inspect)
    {
        const auto selected = result.environment_selection();
        if (auto evidence = options.inspect(selected))
        {
            plan_dependencies(result.environment_plan, selected, std::move(*evidence), options);
        }
    }

    return result;
}

int execute_plan(const ResolvedPlan &plan, const std::function<int(const ResolvedStep &, size_t)> &perform,
                 const VerifyEnvironment &verify)
{
    for (const auto &step : plan.steps())
    {
        if (step.package.content_policy)
        {
            require_content_policy_scenes(*step.package.content_policy, !step.package.scenes.empty());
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

    if (setup || qualified || environment.recipe_version || environment.recipe != engine_default_environment)
    {
        if (!verify || (environment.status != EnvironmentPlanStatus::Ready &&
                        environment.status != EnvironmentPlanStatus::Preparable))
        {
            throw std::invalid_argument("The workflow environment is not ready for execution");
        }

        verify(environment);
    }

    size_t index = 0;
    for (const auto &step : plan.steps())
    {
        ++index;
        if (step.operation == Operation::Setup)
        {
            continue;
        }

        if (const auto status = perform(step, index); status != 0)
        {
            return status;
        }
    }

    return 0;
}
} // namespace dh
