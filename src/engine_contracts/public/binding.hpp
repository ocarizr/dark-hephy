#pragma once

#include <artifacts/contracts/package_options.hpp>
#include <build_specification/specification.hpp>
#include <content_policy/contracts/policy.hpp>
#include <filesystem>
#include <functional>
#include <models/operation.hpp>
#include <models/source_location.hpp>
#include <optional>
#include <result/result.hpp>
#include <source_evidence/snapshot.hpp>
#include <span>
#include <vector>

namespace dh
{
enum class Capability
{
    EditorBuild,
    AssetValidation,
    AutomationTests,
    Compilation,
    Packaging,
    PackageSceneSelection,
    PackageBootScene,
    StrictPackage,
    PackageIoStore,
    PackageContentPolicy,
};

struct ResolvedBuild;

struct PackageNamingRules
{
    std::string_view display_name{};
    bool (*use_project_name)(const ResolvedBuild &) = nullptr;
};

struct EngineAdapter
{
    std::string_view provider;
    std::span<const Capability> capabilities;
    PackageNamingRules package_naming{};
};

struct ResolvedScene
{
    std::string name;
    std::string asset_id;
    SourceLocation source;
    bool operator==(const ResolvedScene &) const = default;
};

struct ResolvedContentPolicy
{
    std::string name;
    content::Policy policy;
    SourceLocation source;
    bool operator==(const ResolvedContentPolicy &) const = default;
};

inline Result<void> require_content_policy_scenes(const ResolvedContentPolicy &selection, bool has_scenes)
{
    if (!has_scenes)
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput,
             at_source(selection.source, "package uses content_policy @" + selection.name +
                                             "; content policy enforcement requires explicit scenes")});
    }

    return Result<void>::success();
}

struct ResolvedPackageOptions
{
    std::vector<ResolvedScene> scenes;
    std::optional<ResolvedScene> boot;
    std::optional<bool> strict;
    std::optional<std::string> name{};
    std::optional<std::string> source_revision{};
    std::optional<SourceSnapshot> project_snapshot{};
    std::optional<PackageArchive> archive{};
    std::optional<ResolvedContentPolicy> content_policy{};
    std::optional<PackageContainer> container{};
    bool operator==(const ResolvedPackageOptions &) const = default;
};

struct ResolvedBuild
{
    build::BuildSpecification specification;
    std::optional<std::string> target{};
    std::optional<std::int64_t> editor_code_changelist{};

    Result<build::Identity> identity(std::string_view engine) const
    {
        auto architecture = build::native_architecture(specification.platform);
        if (auto *error = architecture.error_if())
        {
            return Result<build::Identity>::failure(std::move(*error));
        }

        return Result<build::Identity>::success(std::string(engine), specification.role,
                                                specification.configuration, specification.platform,
                                                *architecture.value_if(), target);
    }

    bool operator==(const ResolvedBuild &) const = default;
};

struct EngineSetupAction
{
    std::string name;
    std::filesystem::path source;
    std::vector<std::string> arguments;
    std::vector<std::string_view> provides{};
    bool operator==(const EngineSetupAction &) const = default;
};

using QualifyBuildTarget =
    std::function<std::string(const build::BuildSpecification &, const ResolvedPackageOptions &)>;

struct PackageNamingEvidence
{
    std::optional<std::string> target{};
    std::optional<std::string> engine_version{};
    std::optional<std::string> source_revision{};
    std::optional<std::int64_t> source_changelist{};
    std::optional<SourceSnapshot> project_snapshot{};
    std::string source_diagnostic{};
    std::string_view engine_display_name{};
};

namespace engine
{
struct BoundOperation
{
    Operation operation;
    std::optional<ResolvedBuild> build{};
    ResolvedPackageOptions package{};
};
} // namespace engine
} // namespace dh
