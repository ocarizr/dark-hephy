#pragma once

#include <application/publication_policy.hpp>
#include <result/throwing_boundary.hpp>

namespace dh::production::planning
{
inline StorePlanningFacts describe_store(const StoreResource &store)
{
    StorePlanningFacts facts;
    facts.supported = store.provider.value == artifacts::directory_provider || store.http ||
                      store.provider.value == artifacts::perforce_provider;
    facts.uses_archive_producer = store.provider.value == artifacts::perforce_provider;
    facts.archive = store.archive;
    if (store.credential)
    {
        facts.access_credential = &*store.credential;
    }

    if (store.http)
    {
        facts.archive_requirement = "HTTP publication requires archive = zip";
        if (store.http->authorization)
        {
            facts.request_credential = &*store.http->authorization;
        }
    }
    else if (store.archive != artifacts::ArchivePublication{} || store.credential)
    {
        facts.archive_requirement =
            "directory transfer = move, latest = true or credential requires archive publication";
    }

    return facts;
}

inline EditorBundleSelection select_editor_bundle(const Definition &file, std::span<const Step> steps,
                                                  size_t index, HostTarget host)
{
    const auto &bundle = steps[index];
    const auto prior = steps.first(index);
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

    const auto variant = dh::legacy::value_or_throw(bind_build_request(*producer, host));
    if (variant.role != build::BuildRole::Editor ||
        variant.configuration != build::BuildConfiguration::Development)
    {
        throw std::invalid_argument(at_source(
            bundle.source, "UGS bundles require a preceding Windows Development Unreal Editor build"));
    }

    if (bundle.editor_bundle->name)
    {
        dh::legacy::value_or_throw(artifacts::validate_logical_name(bundle.editor_bundle->name->value));
    }

    const auto name =
        bundle.editor_bundle->name
            ? bundle.editor_bundle->name->value
            : dh::legacy::value_or_throw(artifacts::project_stem(file.engine.project)) + "-Editor";
    return {static_cast<size_t>(std::distance(producer, prior.rend())), name,
            "UGS editor target qualification is unavailable", "UGS game target qualification is unavailable"};
}

inline ArchiveBinding bind_archive(const Definition &file, std::span<const Step> steps, size_t index,
                                   HostTarget host, const std::string &store_name)
{
    const auto &step = steps[index];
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
        const auto name =
            producer.editor_bundle->name
                ? producer.editor_bundle->name->value
                : dh::legacy::value_or_throw(artifacts::project_stem(file.engine.project)) + "-Editor";
        if (path.ends_with('/' + dh::legacy::value_or_throw(artifacts::zip_filename(name))))
        {
            return {store_name, path, index};
        }
    }
    else if (producer.ugs_update && !path.ends_with(".zip"))
    {
        const auto destination = path + '/' + std::string(artifacts::ugs_zip_name(*producer.ugs_update));
        if (artifacts::valid_depot_path(destination))
        {
            return {store_name, destination, index};
        }
    }

    throw std::invalid_argument(at_source(
        step.source, "Perforce store path does not match its preceding Editor ZIP or UGS update base"));
}

inline void validate_independent_archive(const Definition &file, std::span<const Step> steps, size_t index,
                                         HostTarget host)
{
    const auto &step = steps[index];
    if (index != 0 || host != HostTarget::Windows || file.engine.provider != "unreal" || !step.ugs_update ||
        steps.size() > 2 ||
        (steps.size() == 2 &&
         (steps.back().operation != Operation::Publish || !steps.back().publish_to ||
          !file.stores.contains(steps.back().publish_to->value) ||
          file.stores.at(steps.back().publish_to->value).provider.value != artifacts::perforce_provider)))
    {
        throw std::invalid_argument(
            at_source(step.source, "ugs_update requires an independent Windows Unreal workflow with "
                                   "optional Perforce publication"));
    }
}

inline constexpr PlanningPolicy policy{describe_store, select_editor_bundle, validate_independent_archive,
                                       bind_archive};
} // namespace dh::production::planning
