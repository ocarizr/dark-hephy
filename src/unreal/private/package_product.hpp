#pragma once
#include "adapter_internals.hpp"
#include <algorithm>
#include <platform_contracts/paths.hpp>

namespace dh::unreal_detail
{
namespace fs = std::filesystem;

inline Result<std::string_view> package_container_name(dh::PackageContainer container)
{
    using dh::PackageContainer;
    switch (container)
    {
    case PackageContainer::Pak:
        return Result<std::string_view>::success("pak");
    case PackageContainer::IoStore:
        return Result<std::string_view>::success("iostore");
    case PackageContainer::ProjectDefault:
        return Result<std::string_view>::success("project_default");
    }

    return Result<std::string_view>::failure({ErrorCode::InvalidState, "Unknown package container"});
}

inline constexpr std::string_view content_report_filename = "content-report.json";

inline Result<PackageContainer> require_selected_build(bool qualified, bool io_store,
                                                       const ResolvedPackageOptions &options)
{
    const auto requested = options.container.value_or(PackageContainer::Pak);
    if (!qualified || (requested != PackageContainer::Pak && !io_store))
    {
        return Result<PackageContainer>::failure(
            {ErrorCode::InvalidInput,
             "Unreal selected packaging requires a qualified engine and container mode"});
    }

    if (options.content_policy && !io_store)
    {
        return Result<PackageContainer>::failure(
            {ErrorCode::InvalidInput,
             "Unreal content policy enforcement requires a qualified UE 5.9.0 installation"});
    }

    return Result<PackageContainer>::success(requested);
}

class StrictPackageVerification
{
  public:
    static Result<artifacts::VerifiedProduct> product(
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

        const auto &perforce = options.project_snapshot;
        if (perforce && perforce->state != source_control::State::Verified)
        {
            return Result<artifacts::VerifiedProduct>::failure(
                {ErrorCode::DependencyFailure,
                 "Verified package requires a clean, complete Perforce project snapshot"});
        }

        auto project = platform::path_to_utf8(source.filename());
        if (auto *error = project.error_if())
        {
            return Result<artifacts::VerifiedProduct>::failure(std::move(*error));
        }

        artifacts::Manifest manifest{
            artifacts::GamePackage{identity.role},
            {.project = std::move(*project.value_if()),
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
        return Result<artifacts::VerifiedProduct>::success(artifacts::VerifiedProduct{
            std::move(manifest), stage, legacy_schema1,
            options.content_policy ? stage.parent_path() / content_report_filename : fs::path{}});
    }
};
} // namespace dh::unreal_detail
