#include "planning_context.hpp"
#include <algorithm>
#include <set>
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

Result<StoreIterator> bind_publish_store(const Definition &file, const Step &step)
{
    if (!step.publish_to)
    {
        return Result<StoreIterator>::failure(
            {ErrorCode::InvalidInput, "publish requires a store reference"});
    }

    const auto &to = *step.publish_to;
    const auto store = file.stores.find(to.value);
    if (!unbound(to.source) && store == file.stores.end())
    {
        if (file.edition == DefinitionEdition::Format2)
        {
            return Result<StoreIterator>::failure(
                fail_reference(file, store_kind, to.value, to.source, file.stores));
        }

        return Result<StoreIterator>::failure(
            {ErrorCode::InvalidInput, at_source(to.source, "unknown store: " + to.value)});
    }

    return Result<StoreIterator>::success(store);
}

StorePlanningFacts store_facts(const Definition &file, StoreIterator store, const PlanningPolicy &policy)
{
    return policy.describe_store && store != file.stores.end() ? policy.describe_store(store->second)
                                                               : StorePlanningFacts{};
}

Result<void> require_game_package_producer(const Step &publication, const Step *package)
{
    if (!package || !package->package.strict ||
        (bound(package->package.strict) && !package->package.strict->value))
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput,
             at_source(publication.publish_to->source,
                       "publish requires the nearest preceding package to use strict = true")});
    }

    return Result<void>::success();
}

Result<std::optional<artifacts::ArchivePublication>> bind_archive_publication(const Step &step,
                                                                              const Step *package,
                                                                              const StorePlanningFacts &facts)
{
    if (step.publish_archive)
    {
        if (!package || !package->package.archive)
        {
            return Result<std::optional<artifacts::ArchivePublication>>::failure(
                {ErrorCode::InvalidInput,
                 at_source(step.publish_archive->source,
                           "archive publication requires archive = zip on the nearest preceding package")});
        }

        return Result<std::optional<artifacts::ArchivePublication>>::success(
            std::optional<artifacts::ArchivePublication>{facts.archive});
    }

    if (!facts.archive_requirement.empty())
    {
        return Result<std::optional<artifacts::ArchivePublication>>::failure(
            {ErrorCode::InvalidInput, at_source(step.publish_to->source, facts.archive_requirement)});
    }

    return Result<std::optional<artifacts::ArchivePublication>>::success(
        std::optional<artifacts::ArchivePublication>{});
}

namespace
{
Result<void> bind_publication_credentials(const Definition &file, const StorePlanningFacts &facts,
                                          PublishEffect &effect)
{
    for (const auto *reference : {facts.request_credential, facts.access_credential})
    {
        if (reference)
        {
            auto credential = bind_secret(file, *reference);
            if (auto *error = credential.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            effect.credential = std::move(*credential.value_if());
        }
    }

    return Result<void>::success();
}
} // namespace

Result<void> resolve_publication(const PlanStepContext &context, ResolvedStep &resolved)
{
    const auto &[file, steps, prior, index, package_step, host, adapter, policy] = context;
    const auto &step = steps[index];
    auto bind_publish_store_result = bind_publish_store(file, step);
    if (auto *error = bind_publish_store_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto store = std::move(*bind_publish_store_result.value_if());
    if (store == file.stores.end())
    {
        return Result<void>::failure({ErrorCode::InvalidState, "Missing bound publication store"});
    }

    const auto facts = store_facts(file, store, policy);
    if (facts.uses_archive_producer)
    {
        auto bind_selected_archive_result =
            bind_selected_archive(policy, file, steps, index, host, store->first);
        if (auto *error = bind_selected_archive_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        resolved.archive_publish = std::move(*bind_selected_archive_result.value_if());
        return Result<void>::success();
    }

    const auto *package = package_step ? &steps[package_step - 1] : nullptr;
    auto require_game_package_producer_result = require_game_package_producer(step, package);
    if (auto *error = require_game_package_producer_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (package_step == 0 || package_step > prior.size())
    {
        return Result<void>::failure({ErrorCode::InvalidState, "Missing planned package producer"});
    }

    const auto &producer = prior[package_step - 1];
    if (producer.package.strict != true)
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput,
             at_source(step.publish_to->source,
                       "publish requires the nearest preceding package to use strict = true")});
    }

    if (!producer.build)
    {
        return Result<void>::failure(
            {ErrorCode::InvalidState, "Missing build identity for package producer"});
    }

    auto identity_result = producer.build->identity(adapter.provider);
    if (auto *error = identity_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto identity = std::move(*identity_result.value_if());
    auto bind_archive_publication_result = bind_archive_publication(step, package, facts);
    if (auto *error = bind_archive_publication_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    resolved.publish =
        PublishEffect{{store->first, artifacts::GamePackage{identity.role}, std::move(identity),
                       producer.package.name, std::move(*bind_archive_publication_result.value_if())},
                      store->second.path.value,
                      package_step};
    return bind_publication_credentials(file, facts, *resolved.publish);
}

} // namespace workflow_detail

namespace
{
Result<build::BuildSpecification> resolve_step_request(const Step &step, build::BuildOperation operation,
                                                       const build::BuildOptions &options, HostTarget host)
{
    auto binding = build::resolve(operation, options, host);
    if (auto *error = binding.error_if())
    {
        const auto &request = step.build;
        auto source = step.source;
        if (bound(request.platform))
        {
            const auto native = build::resolve(operation, {}, host);
            if (!native)
            {
                // The previous host validation surfaced this diagnostic before adding a span.
                return binding;
            }

            if (request.platform->value != native.value_if()->platform)
            {
                return Result<build::BuildSpecification>::failure(
                    {error->code, at_source(request.platform->source, error->message)});
            }
        }

        if (operation == build::BuildOperation::Package && bound(request.role))
        {
            source = request.role->source;
        }
        else if (bound(request.configuration))
        {
            source = request.configuration->source;
        }

        return Result<build::BuildSpecification>::failure({error->code, at_source(source, error->message)});
    }

    return binding;
}

} // namespace

Result<build::BuildSpecification> bind_build_request(const Step &step, HostTarget host)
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
    return resolve_step_request(step, operation, options, host);
}

namespace workflow_detail
{
Result<SecretBinding> bind_secret(const Definition &file, const Located<std::string> &reference)
{
    const auto secret = file.secret_inputs.find(reference.value);
    if (secret == file.secret_inputs.end())
    {
        return Result<SecretBinding>::failure(
            {ErrorCode::InvalidInput,
             at_source(reference.source, "unknown secret input '" + reference.value + "'")});
    }

    const auto store = file.secret_stores.find(secret->second.value);
    if (store == file.secret_stores.end())
    {
        return Result<SecretBinding>::failure(
            {ErrorCode::InvalidInput,
             at_source(secret->second.source, "unknown secret store '" + secret->second.value + "'")});
    }

    return Result<SecretBinding>::success(SecretBinding{secret->first, store->first, store->second.value});
}

Result<SecretBinding> bind_secret(const Definition &file, const Step &step)
{
    if (!step.secret_input)
    {
        return Result<SecretBinding>::failure(
            {ErrorCode::InvalidInput, "consume_secret requires an input reference"});
    }

    return bind_secret(file, *step.secret_input);
}

namespace
{
Result<void> validate_publication(const Definition &file, const std::vector<Step> &steps, size_t index,
                                  const Step *package, HostTarget host, const PlanningPolicy &policy)
{
    const auto &step = steps[index];
    auto bind_publish_store_result = bind_publish_store(file, step);
    if (auto *error = bind_publish_store_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto store = std::move(*bind_publish_store_result.value_if());
    const auto facts = store_facts(file, store, policy);
    if (facts.uses_archive_producer)
    {
        if (!policy.bind_archive)
        {
            return Result<void>::failure(
                {ErrorCode::InvalidInput,
                 at_source(step.source, "Archive publication planning is unavailable")});
        }

        auto bind_selected_archive_result =
            bind_selected_archive(policy, file, steps, index, host, store->first);
        if (auto *error = bind_selected_archive_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        return Result<void>::success();
    }

    auto require_game_package_producer_result = require_game_package_producer(step, package);
    if (auto *error = require_game_package_producer_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto bind_archive_publication_result = bind_archive_publication(step, package, facts);
    if (auto *error = bind_archive_publication_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::success();
}

Result<void> validate_setup(const Step &step, size_t index, bool has_setup)
{
    if (has_setup)
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, at_source(step.source, "setup may appear only once")});
    }

    if (index != 0)
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, at_source(step.source, "setup must be the first operation")});
    }

    return Result<void>::success();
}

Result<void> validate_product_step(const Definition &file, const std::vector<Step> &steps, size_t index,
                                   HostTarget host, const PlanningPolicy &policy)
{
    const auto &step = steps[index];
    if (step.operation == Operation::EditorBundle)
    {
        if (!policy.select_editor_bundle)
        {
            return Result<void>::failure(
                {ErrorCode::InvalidInput, at_source(step.source, "Editor bundle planning is unavailable")});
        }

        auto read_selection_result = read_selection(policy, file, steps, index, host);
        if (auto *error = read_selection_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        return Result<void>::success();
    }

    if (!policy.validate_independent_archive)
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, at_source(step.source, "Independent archive planning is unavailable")});
    }

    auto validate_selected_archive_result = validate_selected_archive(policy, file, steps, index, host);
    if (auto *error = validate_selected_archive_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::success();
}

Result<void> validate_package_build(const Definition &file, const Step &step, HostTarget host)
{
    auto build = bind_build_request(step, host);
    if (auto *error = build.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto package = bind_package(file, step.package);
    if (auto *error = package.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::success();
}

Result<void> validate_consumption(const Definition &file, const Step &step,
                                  std::set<std::string, std::less<>> &consumed)
{
    auto secret = bind_secret(file, step);
    if (auto *error = secret.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (!consumed.insert(std::move(secret.value_if()->name)).second)
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput,
             at_source(step.source, "secret input may be consumed only once per workflow")});
    }

    return Result<void>::success();
}
} // namespace

Result<void> validate_workflow_steps(const Definition &file, const std::vector<Step> &steps, HostTarget host,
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
        case Operation::Build: {
            auto bind_build_request_2_result = bind_build_request(step, host);
            if (auto *error = bind_build_request_2_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            break;
        }
        case Operation::Package: {
            auto checked = validate_package_build(file, step, host);
            if (!checked)
            {
                return checked;
            }

            package = &step;
            break;
        }
        case Operation::Publish: {
            auto validate_publication_result =
                validate_publication(file, steps, index, package, host, policy);
            if (auto *error = validate_publication_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            break;
        }
        case Operation::UgsUpdate:
        case Operation::EditorBundle: {
            auto validate_product_step_result = validate_product_step(file, steps, index, host, policy);
            if (auto *error = validate_product_step_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            break;
        }
        case Operation::ConsumeSecret: {
            auto checked = validate_consumption(file, step, consumed);
            if (!checked)
            {
                return checked;
            }

            break;
        }
        case Operation::Setup: {
            auto validate_setup_result = validate_setup(step, index, has_setup);
            if (auto *error = validate_setup_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            has_setup = true;
            break;
        }
        default:
            break;
        }
    }

    return Result<void>::success();
}
} // namespace workflow_detail

using namespace workflow_detail;

Result<void> validate_bindings(const Definition &file, HostTarget host, const PlanningPolicy &policy)
{
    for (const auto &[name, store] : file.stores)
    {
        const auto facts = policy.describe_store ? policy.describe_store(store) : StorePlanningFacts{};
        if (!facts.supported)
        {
            return Result<void>::failure(
                {ErrorCode::InvalidInput,
                 at_source(store.provider.source,
                           "unsupported store provider for " + name + ": " + store.provider.value)});
        }

        if (facts.access_credential)
        {
            auto bind_secret_2_result = bind_secret(file, *facts.access_credential);
            if (auto *error = bind_secret_2_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }

        if (facts.request_credential)
        {
            auto bind_secret_result = bind_secret(file, *facts.request_credential);
            if (auto *error = bind_secret_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
    }

    const auto catalog = offline_environment_recipes(file);
    for (const auto &recipe : catalog)
    {
        auto validate_environment_recipe_result = validate_environment_recipe(file, catalog, recipe.id);
        if (auto *error = validate_environment_recipe_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    for (const auto &[name, pipeline] : file.pipelines)
    {
        auto bind_pipeline_environment_result = bind_pipeline_environment(file, pipeline);
        if (auto *error = bind_pipeline_environment_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto validate_workflow_steps_result = validate_workflow_steps(file, pipeline.steps, host, policy);
        if (auto *error = validate_workflow_steps_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    return Result<void>::success();
}

} // namespace dh
