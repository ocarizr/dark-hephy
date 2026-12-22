#include "planning_context.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>
#include <utility>

namespace dh
{
namespace workflow_detail
{
bool has_explicit_build_request(const Step &step)
{
    return step.operation == Operation::Build || step.build.role || step.build.configuration ||
           step.build.platform || step.build.target;
}

StoreIterator bind_publish_store(const Definition &file, const Step &step)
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

StorePlanningFacts store_facts(const Definition &file, StoreIterator store, const PlanningPolicy &policy)
{
    return policy.describe_store && store != file.stores.end() ? policy.describe_store(store->second)
                                                               : StorePlanningFacts{};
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
                                                                      const StorePlanningFacts &facts)
{
    if (step.publish_archive)
    {
        if (!package || !package->package.archive)
        {
            throw std::invalid_argument(
                at_source(step.publish_archive->source,
                          "archive publication requires archive = zip on the nearest preceding package"));
        }

        return facts.archive;
    }

    if (!facts.archive_requirement.empty())
    {
        throw std::invalid_argument(at_source(step.publish_to->source, facts.archive_requirement));
    }

    return {};
}

void resolve_publication(const PlanStepContext &context, ResolvedStep &resolved)
{
    const auto &[file, steps, prior, index, package_step, host, adapter, policy] = context;
    const auto &step = steps[index];
    const auto store = bind_publish_store(file, step);
    const auto facts = store_facts(file, store, policy);
    if (facts.uses_archive_producer)
    {
        resolved.archive_publish = policy.bind_archive(file, steps, index, host, store->first);
        return;
    }

    const auto *package = package_step ? &steps[package_step - 1] : nullptr;
    require_game_package_producer(step, package);
    const auto &producer = prior.at(package_step - 1);
    if (producer.package.strict != true)
    {
        throw std::invalid_argument(at_source(
            step.publish_to->source, "publish requires the nearest preceding package to use strict = true"));
    }

    auto identity = producer.build.value().identity(adapter.provider);
    resolved.publish =
        PublishEffect{{store->first, artifacts::GamePackage{identity.role}, std::move(identity),
                       producer.package.name, bind_archive_publication(step, package, facts)},
                      store->second.path.value,
                      package_step};
    if (facts.request_credential)
    {
        resolved.publish->credential = bind_secret(file, *facts.request_credential);
    }

    if (facts.access_credential)
    {
        resolved.publish->credential = bind_secret(file, *facts.access_credential);
    }
}

} // namespace workflow_detail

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

namespace workflow_detail
{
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

namespace
{
void validate_publication(const Definition &file, const std::vector<Step> &steps, size_t index,
                          const Step *package, HostTarget host, const PlanningPolicy &policy)
{
    const auto &step = steps[index];
    const auto store = bind_publish_store(file, step);
    const auto facts = store_facts(file, store, policy);
    if (facts.uses_archive_producer)
    {
        if (!policy.bind_archive)
        {
            throw std::invalid_argument(
                at_source(step.source, "Archive publication planning is unavailable"));
        }

        policy.bind_archive(file, steps, index, host, store->first);
        return;
    }

    require_game_package_producer(step, package);
    bind_archive_publication(step, package, facts);
}

void validate_setup(const Step &step, size_t index, bool has_setup)
{
    if (has_setup)
    {
        throw std::invalid_argument(at_source(step.source, "setup may appear only once"));
    }

    if (index != 0)
    {
        throw std::invalid_argument(at_source(step.source, "setup must be the first operation"));
    }
}

void validate_product_step(const Definition &file, const std::vector<Step> &steps, size_t index,
                           HostTarget host, const PlanningPolicy &policy)
{
    const auto &step = steps[index];
    if (step.operation == Operation::EditorBundle)
    {
        if (!policy.select_editor_bundle)
        {
            throw std::invalid_argument(at_source(step.source, "Editor bundle planning is unavailable"));
        }

        policy.select_editor_bundle(file, steps, index, host);
        return;
    }

    if (!policy.validate_independent_archive)
    {
        throw std::invalid_argument(at_source(step.source, "Independent archive planning is unavailable"));
    }

    policy.validate_independent_archive(file, steps, index, host);
}
} // namespace

void validate_workflow_steps(const Definition &file, const std::vector<Step> &steps, HostTarget host,
                             const PlanningPolicy &policy)
{
    const Step *package = nullptr;
    bool has_setup = false;
    std::set<std::string, std::less<>> consumed;
    for (size_t index = 0; index < steps.size(); ++index)
    {
        const auto &step = steps[index];
        switch (step.operation)
        {
        case Operation::Build:
            bind_build_request(step, host);
            break;
        case Operation::Package:
            bind_build_request(step, host);
            bind_package(file, step.package);
            package = &step;
            break;
        case Operation::Publish:
            validate_publication(file, steps, index, package, host, policy);
            break;
        case Operation::UgsUpdate:
        case Operation::EditorBundle:
            validate_product_step(file, steps, index, host, policy);
            break;
        case Operation::ConsumeSecret:
            if (!consumed.insert(bind_secret(file, step).name).second)
            {
                throw std::invalid_argument(
                    at_source(step.source, "secret input may be consumed only once per workflow"));
            }

            break;
        case Operation::Setup:
            validate_setup(step, index, has_setup);
            has_setup = true;
            break;
        default:
            break;
        }
    }
}
} // namespace workflow_detail

using namespace workflow_detail;

void validate_bindings(const Definition &file, HostTarget host, const PlanningPolicy &policy)
{
    for (const auto &[name, store] : file.stores)
    {
        const auto facts = policy.describe_store ? policy.describe_store(store) : StorePlanningFacts{};
        if (!facts.supported)
        {
            throw std::invalid_argument(
                at_source(store.provider.source,
                          "unsupported store provider for " + name + ": " + store.provider.value));
        }

        if (facts.access_credential)
        {
            bind_secret(file, *facts.access_credential);
        }

        if (facts.request_credential)
        {
            bind_secret(file, *facts.request_credential);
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
        validate_workflow_steps(file, pipeline.steps, host, policy);
    }
}

} // namespace dh
