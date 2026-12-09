#pragma once
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace dh
{
enum class Operation
{
    BuildEditor,
    Validate,
    Test,
    Package,
    Publish,
};

struct OperationSpec
{
    Operation operation;
    std::string_view spelling;
    bool allowed_in_pipeline;
};

inline constexpr OperationSpec build_editor_operation{Operation::BuildEditor, "build_editor", false};
inline constexpr OperationSpec validate_operation{Operation::Validate, "validate", true};
inline constexpr OperationSpec test_operation{Operation::Test, "test", true};
inline constexpr OperationSpec package_operation{Operation::Package, "package", true};
inline constexpr OperationSpec publish_operation{Operation::Publish, "publish", true};
inline constexpr std::string_view directory_provider = "directory";
inline constexpr OperationSpec operations[]{build_editor_operation, validate_operation, test_operation,
                                            package_operation, publish_operation};

inline constexpr std::string_view preflight_workflow = "preflight";
inline constexpr std::string_view validate_workflow = validate_operation.spelling;
inline constexpr std::string_view test_workflow = test_operation.spelling;
inline constexpr std::string_view package_workflow = package_operation.spelling;
inline constexpr std::string_view reserved_lightbake_workflow = "lightbake";
inline constexpr std::string_view builtin_workflows[]{preflight_workflow, validate_workflow, test_workflow,
                                                      package_workflow};

struct SourceLocation
{
    size_t byte = 0;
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

using SceneReference = Located<std::string>;

struct PackageOptions
{
    std::optional<Located<std::vector<SceneReference>>> scenes;
    std::optional<SceneReference> boot;
    std::optional<Located<bool>> strict;
    bool operator==(const PackageOptions &) const = default;
};

struct Step
{
    Operation operation;
    PackageOptions package{};
    std::optional<Located<std::string>> publish_to{};
    bool operator==(const Step &) const = default;
};

struct EngineResource
{
    std::string provider;
    std::string project;
    std::map<std::string, Located<std::string>, std::less<>> scenes{};
};

struct StoreResource
{
    Located<std::string> provider;
    Located<std::string> path;
};

struct Definition
{
    EngineResource engine;
    std::map<std::string, std::vector<Step>, std::less<>> pipelines;
    std::map<std::string, StoreResource, std::less<>> stores{};
};
} // namespace dh
