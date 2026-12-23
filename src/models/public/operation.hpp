#pragma once
#include <algorithm>
#include <iterator>
#include <result/result.hpp>
#include <string_view>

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
inline constexpr OperationSpec operations[]{
    build_editor_operation,  build_operation,     validate_operation, test_operation,
    package_operation,       publish_operation,   setup_operation,    consume_secret_operation,
    editor_bundle_operation, ugs_update_operation};

inline Result<std::string_view> operation_name(Operation operation)
{
    const auto spec = std::ranges::find(operations, operation, &OperationSpec::operation);
    if (spec == std::end(operations))
    {
        return Result<std::string_view>::failure({ErrorCode::InvalidState, "Unknown operation"});
    }

    return Result<std::string_view>::success(spec->spelling);
}
} // namespace dh
