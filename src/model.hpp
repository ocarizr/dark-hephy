#pragma once
#include "artifact_options.hpp"
#include "build.hpp"
#include "content_policy.hpp"
#include "environment.hpp"
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace dh
{
enum class Operation
{
    BuildEditor,
    Build,
    Validate,
    Test,
    Package,
    Publish,
    EditorBundle,
    UgsUpdate,
    Setup,
    ConsumeSecret,
};

struct OperationSpec
{
    Operation operation;
    std::string_view spelling;
    bool allowed_in_pipeline;
};

inline constexpr OperationSpec build_editor_operation{Operation::BuildEditor, "build_editor", false};
inline constexpr OperationSpec build_operation{Operation::Build, "build", true};
inline constexpr OperationSpec validate_operation{Operation::Validate, "validate", true};
inline constexpr OperationSpec test_operation{Operation::Test, "test", true};
inline constexpr OperationSpec package_operation{Operation::Package, "package", true};
inline constexpr OperationSpec editor_bundle_operation{Operation::EditorBundle, "editor_bundle", true};
inline constexpr OperationSpec ugs_update_operation{Operation::UgsUpdate, "ugs_update", true};
inline constexpr OperationSpec publish_operation{Operation::Publish, "publish", true};
inline constexpr OperationSpec setup_operation{Operation::Setup, "setup", true};
inline constexpr OperationSpec consume_secret_operation{Operation::ConsumeSecret, "consume_secret", true};
inline constexpr std::string_view directory_provider = "directory";
inline constexpr OperationSpec operations[]{
    build_editor_operation,  build_operation,     validate_operation, test_operation,
    package_operation,       publish_operation,   setup_operation,    consume_secret_operation,
    editor_bundle_operation, ugs_update_operation};
inline constexpr std::string_view engine_default_environment = "engine.default";

inline constexpr std::string_view preflight_workflow = "preflight";
inline constexpr std::string_view build_workflow = build_operation.spelling;
inline constexpr std::string_view validate_workflow = validate_operation.spelling;
inline constexpr std::string_view test_workflow = test_operation.spelling;
inline constexpr std::string_view package_workflow = package_operation.spelling;
inline constexpr std::string_view reserved_lightbake_workflow = "lightbake";
inline constexpr std::string_view builtin_workflows[]{preflight_workflow, validate_workflow, test_workflow,
                                                      package_workflow, build_workflow};

enum class DefinitionEdition
{
    Format1,
    Format2,
};

enum class SourceToken
{
    Unspecified,
    Identifier,
    String,
    Reference,
    VariableReference,
    StringTemplate,
    UnboundInput,
    Boolean,
    Integer,
    Array,
    Object,
    End,
    Other,
};

struct SourceLocation
{
    size_t byte = 0;
    size_t length = 0;
    SourceToken token = SourceToken::Unspecified;
    bool operator==(const SourceLocation &) const = default;
};

inline std::string at_source(SourceLocation source, std::string_view message)
{
    if (source.byte != 0)
    {
        return "byte " + std::to_string(source.byte) + ": " + std::string(message);
    }

    return std::string(message);
}

template <typename T> struct Located
{
    T value;
    SourceLocation source;
    bool operator==(const Located &) const = default;
};

inline bool unbound(SourceLocation source)
{
    return source.token == SourceToken::UnboundInput;
}

template <typename T> bool bound(const std::optional<Located<T>> &field)
{
    return field && !unbound(field->source);
}

struct VariableSource
{
    SourceLocation span;
    std::string file;
};

struct VariableReference
{
    std::string alias;
    std::string name;
    VariableSource source;
};

struct Interpolation
{
    size_t literal_offset;
    VariableReference reference;
};

struct StringTemplate
{
    std::string literal;
    std::vector<Interpolation> interpolations;
};

enum class ValueType
{
    String,
    Boolean,
    Integer,
    Role,
    Configuration,
    Platform,
    Store,
    Environment,
    Scene,
    ContentPolicy,
};

struct ResourceValue
{
    ValueType kind;
    std::string name;
};

struct UnboundInput
{
    ValueType type;
};

using VariableValue =
    std::variant<std::string, bool, std::int64_t, build::BuildRole, build::BuildConfiguration,
                 build::TargetPlatform, ResourceValue, UnboundInput>;

enum class BuildContextVariable
{
    Project,
    Engine,
    EngineVersion,
    Target,
    Role,
    Platform,
    Configuration,
    Revision,
    Changelist,
};

struct BuildContextBinding
{
    BuildContextVariable key;
    std::string_view name;
    ValueType type = ValueType::String;
};

inline constexpr BuildContextBinding build_context_bindings[]{
    {BuildContextVariable::Project, "project"},
    {BuildContextVariable::Engine, "engine"},
    {BuildContextVariable::EngineVersion, "engine_version"},
    {BuildContextVariable::Target, "target"},
    {BuildContextVariable::Role, "role"},
    {BuildContextVariable::Platform, "platform"},
    {BuildContextVariable::Configuration, "configuration"},
    {BuildContextVariable::Revision, "revision"},
    {BuildContextVariable::Changelist, "changelist", ValueType::Integer},
};

struct ContextInterpolation
{
    size_t literal_offset;
    BuildContextVariable key;
    SourceLocation source;
    bool operator==(const ContextInterpolation &) const = default;
};

struct PackageName
{
    std::string literal;
    std::vector<ContextInterpolation> interpolations{};
    bool operator==(const PackageName &) const = default;
};

struct Variable
{
    VariableSource source;
    std::optional<VariableReference> reference;
    std::optional<VariableValue> value;
    bool exported = false;
    std::optional<ValueType> declared_type{};
    std::optional<Located<std::string>> resource_literal{};
    std::optional<Located<std::string>> environment_source{};
    std::optional<StringTemplate> string_template{};
};

using VariableScope = std::map<std::string, Variable, std::less<>>;

using SceneReference = Located<std::string>;

enum class PackageArchive
{
    Zip,
};

struct ContentPolicyId
{
    std::string name;
    bool operator==(const ContentPolicyId &) const = default;
};

using ContentPolicyReference = Located<ContentPolicyId>;

struct PackageOptions
{
    std::optional<Located<std::vector<SceneReference>>> scenes;
    std::optional<SceneReference> boot;
    std::optional<Located<bool>> strict;
    std::optional<Located<PackageArchive>> archive{};
    std::optional<Located<PackageName>> name{};
    std::optional<ContentPolicyReference> content_policy{};
    std::optional<Located<PackageContainer>> container{};
    bool operator==(const PackageOptions &) const = default;
};

struct BuildRequest
{
    std::optional<Located<build::BuildRole>> role;
    std::optional<Located<build::BuildConfiguration>> configuration;
    std::optional<Located<build::TargetPlatform>> platform;
    std::optional<Located<std::string>> target;
    bool operator==(const BuildRequest &) const = default;
};

enum class EditorBundleFormat
{
    Ugs,
};

struct EditorBundleOptions
{
    EditorBundleFormat format;
    std::optional<Located<std::string>> name{};
    bool operator==(const EditorBundleOptions &) const = default;
};

struct Step
{
    Operation operation;
    PackageOptions package{};
    std::optional<Located<std::string>> publish_to{};
    SourceLocation source{};
    BuildRequest build{};
    std::optional<Located<std::string>> secret_input{};
    std::optional<Located<PackageArchive>> publish_archive{};
    std::optional<EditorBundleOptions> editor_bundle{};
    std::optional<artifacts::UgsChannel> ugs_update{};
    bool operator==(const Step &) const = default;
};

struct EnvironmentRequirement
{
    SourceLocation source;
    Located<environment::Version> version;
};

using EnvironmentReference = Located<environment::RecipeId>;

struct EnvironmentDeclaration
{
    SourceLocation source;
    std::optional<EnvironmentReference> parent;
    std::map<environment::RequirementId, EnvironmentRequirement> requirements;
};

struct Pipeline
{
    std::vector<Step> steps;
    std::optional<EnvironmentReference> environment{};
    VariableScope variables{};

    std::string_view selected_environment() const
    {
        return environment ? std::string_view(environment->value.name) : engine_default_environment;
    }
};

struct EngineResource
{
    std::string provider;
    std::string project;
    std::map<std::string, Located<std::string>, std::less<>> scenes{};
    SourceLocation provider_source{};
    SourceLocation project_source{};
};

using HttpBody =
    std::map<std::string, Located<std::variant<VariableValue, BuildContextVariable>>, std::less<>>;

struct HttpStore
{
    artifacts::HttpOptions options;
    HttpBody body;
    std::optional<Located<std::string>> authorization;
};

struct StoreResource
{
    Located<std::string> provider;
    Located<std::string> path;
    artifacts::ArchivePublication archive{};
    std::optional<HttpStore> http{};
    std::optional<Located<std::string>> credential{};
};

enum class SecretProvider
{
    AzureKeyVault,
    AwsSecretsManager,
};

inline constexpr std::string_view azure_key_vault_provider = "azure_key_vault";
inline constexpr std::string_view aws_secrets_manager_provider = "aws_secrets_manager";

inline std::string_view secret_provider_name(SecretProvider provider)
{
    return provider == SecretProvider::AzureKeyVault ? azure_key_vault_provider
                                                     : aws_secrets_manager_provider;
}

struct Definition
{
    EngineResource engine;
    std::map<std::string, Pipeline, std::less<>> pipelines;
    std::map<std::string, StoreResource, std::less<>> stores{};
    std::map<std::string, EnvironmentDeclaration, std::less<>> environments{};
    DefinitionEdition edition = DefinitionEdition::Format1;
    VariableScope globals{};
    std::map<std::filesystem::path, VariableScope> modules{};
    std::map<std::string, Located<SecretProvider>, std::less<>> secret_stores{};
    std::map<std::string, Located<std::string>, std::less<>> secret_inputs{};
    bool has_unbound_inputs = false;
    std::map<std::string, Located<content::Policy>, std::less<>> content_policies{};
};
} // namespace dh
