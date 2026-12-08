#pragma once
#include <functional>
#include <map>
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
inline constexpr OperationSpec operations[]{build_editor_operation, validate_operation, test_operation,
                                            package_operation};

inline constexpr std::string_view preflight_workflow = "preflight";
inline constexpr std::string_view validate_workflow = validate_operation.spelling;
inline constexpr std::string_view test_workflow = test_operation.spelling;
inline constexpr std::string_view package_workflow = package_operation.spelling;
inline constexpr std::string_view reserved_lightbake_workflow = "lightbake";
inline constexpr std::string_view builtin_workflows[]{preflight_workflow, validate_workflow, test_workflow,
                                                      package_workflow};

struct EngineResource
{
    std::string provider;
    std::string project;
};

struct Definition
{
    EngineResource engine;
    std::map<std::string, std::vector<Operation>, std::less<>> pipelines;
};
} // namespace dh
