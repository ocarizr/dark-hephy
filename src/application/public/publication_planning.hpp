#pragma once

#include <application/publication_policy.hpp>
#include <result/result.hpp>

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

inline Result<std::string> editor_archive_name(const Definition &file, const auto &bundle)
{
    if (bundle.name)
    {
        return Result<std::string>::success(bundle.name->value);
    }

    auto stem = artifacts::project_stem(file.engine.project);
    if (auto *error = stem.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    return Result<std::string>::success(*stem.value_if() + "-Editor");
}

inline Result<EditorBundleSelection> select_editor_bundle(const Definition &file, std::span<const Step> steps,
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
        return Result<EditorBundleSelection>::failure(
            {ErrorCode::InvalidInput,
             at_source(bundle.source, "UGS bundles require a preceding Windows Development Unreal Editor "
                                      "build without in-place setup")});
    }

    auto request = bind_build_request(*producer, host);
    if (auto *error = request.error_if())
    {
        return Result<EditorBundleSelection>::failure(std::move(*error));
    }

    const auto &variant = *request.value_if();
    if (variant.role != build::BuildRole::Editor ||
        variant.configuration != build::BuildConfiguration::Development)
    {
        return Result<EditorBundleSelection>::failure(
            {ErrorCode::InvalidInput,
             at_source(bundle.source,
                       "UGS bundles require a preceding Windows Development Unreal Editor build")});
    }

    if (bundle.editor_bundle->name)
    {
        auto validated = artifacts::validate_logical_name(bundle.editor_bundle->name->value);
        if (auto *error = validated.error_if())
        {
            return Result<EditorBundleSelection>::failure(std::move(*error));
        }
    }

    auto name = editor_archive_name(file, *bundle.editor_bundle);
    if (auto *error = name.error_if())
    {
        return Result<EditorBundleSelection>::failure(std::move(*error));
    }

    return Result<EditorBundleSelection>::success(EditorBundleSelection{
        static_cast<size_t>(std::distance(producer, prior.rend())), std::move(*name.value_if()),
        "UGS editor target qualification is unavailable", "UGS game target qualification is unavailable"});
}

inline Result<ArchiveBinding> bind_archive(const Definition &file, std::span<const Step> steps, size_t index,
                                           HostTarget host, const std::string &store_name)
{
    const auto &step = steps[index];
    if (host != HostTarget::Windows || file.edition != DefinitionEdition::Format2 || step.publish_archive ||
        index == 0)
    {
        return Result<ArchiveBinding>::failure(
            {ErrorCode::InvalidInput,
             at_source(step.source,
                       "Perforce publish requires a preceding verified UGS archive on Windows")});
    }

    const auto &producer = steps[index - 1];
    const auto store = file.stores.find(store_name);
    if (store == file.stores.end())
    {
        return Result<ArchiveBinding>::failure({ErrorCode::InvalidState, "Missing planned archive store"});
    }

    const auto &path = store->second.path.value;
    if (producer.editor_bundle)
    {
        auto name = editor_archive_name(file, *producer.editor_bundle);
        if (auto *error = name.error_if())
        {
            return Result<ArchiveBinding>::failure(std::move(*error));
        }

        auto filename = artifacts::zip_filename(*name.value_if());
        if (auto *error = filename.error_if())
        {
            return Result<ArchiveBinding>::failure(std::move(*error));
        }

        if (path.ends_with('/' + *filename.value_if()))
        {
            return Result<ArchiveBinding>::success(ArchiveBinding{store_name, path, index});
        }
    }
    else if (producer.ugs_update && !path.ends_with(".zip"))
    {
        const auto destination = path + '/' + std::string(artifacts::ugs_zip_name(*producer.ugs_update));
        if (artifacts::valid_depot_path(destination))
        {
            return Result<ArchiveBinding>::success(ArchiveBinding{store_name, destination, index});
        }
    }

    return Result<ArchiveBinding>::failure(
        {ErrorCode::InvalidInput,
         at_source(step.source,
                   "Perforce store path does not match its preceding Editor ZIP or UGS update base")});
}

inline bool perforce_archive_consumer(const Definition &file, const Step &step)
{
    if (step.operation != Operation::Publish || !step.publish_to)
    {
        return false;
    }

    const auto store = file.stores.find(step.publish_to->value);
    return store != file.stores.end() && store->second.provider.value == artifacts::perforce_provider;
}

inline Result<void> validate_independent_archive(const Definition &file, std::span<const Step> steps,
                                                 size_t index, HostTarget host)
{
    const auto &step = steps[index];
    if (index != 0 || host != HostTarget::Windows || file.engine.provider != "unreal" || !step.ugs_update ||
        steps.size() > 2 || (steps.size() == 2 && !perforce_archive_consumer(file, steps.back())))
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput,
             at_source(step.source, "ugs_update requires an independent Windows Unreal workflow with "
                                    "optional Perforce publication")});
    }

    return Result<void>::success();
}

inline constexpr PlanningPolicy policy{describe_store, select_editor_bundle, validate_independent_archive,
                                       bind_archive};
} // namespace dh::production::planning
