#pragma once
#include "adapter_internals.hpp"
#include <algorithm>

namespace dh::unreal_detail
{
namespace fs = std::filesystem;

inline std::string_view package_container_name(dh::PackageContainer container)
{
    using dh::PackageContainer;
    switch (container)
    {
    case PackageContainer::Pak:
        return "pak";
    case PackageContainer::IoStore:
        return "iostore";
    case PackageContainer::ProjectDefault:
        return "project_default";
    }

    throw std::logic_error("Unknown package container");
}

inline constexpr std::string_view content_report_filename = "content-report.json";

inline PackageContainer require_selected_build(bool qualified, bool io_store,
                                               const ResolvedPackageOptions &options)
{
    const auto requested = options.container.value_or(PackageContainer::Pak);
    if (!qualified || (requested != PackageContainer::Pak && !io_store))
    {
        throw std::invalid_argument(
            "Unreal selected packaging requires a qualified engine and container mode");
    }

    if (options.content_policy && !io_store)
    {
        throw std::invalid_argument(
            "Unreal content policy enforcement requires a qualified UE 5.9.0 installation");
    }

    return requested;
}

class StrictPackageVerification
{
  public:
    static artifacts::VerifiedProduct product(
        const fs::path &source, const fs::path &stage, build::Identity identity,
        artifacts::FileInventory files, const ResolvedPackageOptions &options, std::string engine_revision,
        PackageContainer container, bool legacy_schema1,
        std::optional<artifacts::ContentQualification> content_policy,
        const std::optional<source_control::EngineImport> &engine_import,
        std::int64_t engine_build_changelist)
    {
        artifacts::StrictGameQualification qualification;
        qualification.container = container;
        qualification.content_policy = std::move(content_policy);
        for (const auto &scene : options.scenes)
        {
            if (std::ranges::find(qualification.scenes, scene.asset_id) == qualification.scenes.end())
            {
                qualification.scenes.push_back(scene.asset_id);
            }
        }

        if (options.boot)
        {
            qualification.boot_scene = options.boot->asset_id;
        }

        const auto perforce = package_snapshot(options);
        if (perforce && perforce->state != source_control::State::Verified)
        {
            throw std::runtime_error("Verified package requires a clean, complete Perforce project snapshot");
        }

        artifacts::Manifest manifest{
            artifacts::GamePackage{identity.role},
            {.project = utf8(source.filename()),
             .build = std::move(identity),
             .engine_revision = std::move(engine_revision),
             .source_provider = perforce                  ? std::optional(artifacts::SourceProvider::Perforce)
                                : options.source_revision ? std::optional(artifacts::SourceProvider::Git)
                                                          : std::nullopt,
             .source_revision = options.source_revision,
             .source_changelist = perforce ? perforce->change : std::nullopt,
             .source_code_changelist = perforce ? perforce->code_change : std::nullopt,
             .engine_import_changelist = engine_import ? std::optional(engine_import->change) : std::nullopt,
             .engine_import_sha256 =
                 engine_import ? std::optional(engine_import->attestation_sha256) : std::nullopt,
             .engine_build_changelist =
                 engine_import ? std::optional(engine_build_changelist) : std::nullopt},
            std::move(files),
            std::move(qualification),
            options.name};
        return {std::move(manifest), stage, legacy_schema1,
                options.content_policy ? stage.parent_path() / content_report_filename : fs::path{}};
    }
};
} // namespace dh::unreal_detail
