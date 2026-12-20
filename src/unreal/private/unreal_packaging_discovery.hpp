#pragma once

#include "darkhephy/unreal/unreal_environment.hpp"
#include "darkhephy/unreal/unreal_package.hpp"
#include "darkhephy/unreal/unreal_targets.hpp"

namespace dh::unreal_discovery
{
struct BuildFingerprint
{
    std::string_view path, sha256;
};

enum class NullRhiShaderModel
{
    EngineDefault,
    SM5,
};

struct SelectedPackageBuild
{
    dh::QualifiedUnrealBuild build;
    std::string_view label;
    std::span<const BuildFingerprint> fingerprints;
    std::string_view startup_project;
    std::string_view cook_instigators = "-CookShowInstigators";
    NullRhiShaderModel boot_shader_model = NullRhiShaderModel::EngineDefault;
    dh::PakListingFormat pak_listing = dh::PakListingFormat::QuotedMount;
};

extern const SelectedPackageBuild source_package_build;
bool supports_io_store(const SelectedPackageBuild &build);
const SelectedPackageBuild *selected_package_build(
    const std::filesystem::path &root, HostTarget target,
    std::optional<source_control::EngineImport> *import = nullptr,
    source_control::InspectEngine inspect_source = nullptr);
} // namespace dh::unreal_discovery
