#include "binding_context.hpp"
#include <cstdint>

namespace dh::language
{
Result<void> append_scalar(std::string &text, const VariableValue &value)
{
    if (const auto *string = std::get_if<std::string>(&value))
    {
        text += *string;
    }
    else if (const auto *boolean = std::get_if<bool>(&value))
    {
        text += *boolean ? "true" : "false";
    }
    else if (const auto *integer = std::get_if<std::int64_t>(&value))
    {
        text += std::to_string(*integer);
    }
    else if (const auto *role = std::get_if<build::BuildRole>(&value))
    {
        auto role_name_result = build::role_name(*role);
        if (auto *error = role_name_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        text += std::move(*role_name_result.value_if());
    }
    else if (const auto *configuration = std::get_if<build::BuildConfiguration>(&value))
    {
        auto configuration_name_result = build::configuration_name(*configuration);
        if (auto *error = configuration_name_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        text += std::move(*configuration_name_result.value_if());
    }
    else if (const auto *platform = std::get_if<build::TargetPlatform>(&value))
    {
        auto platform_name_result = build::platform_name(*platform);
        if (auto *error = platform_name_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        text += std::move(*platform_name_result.value_if());
    }
    else
    {
        return Result<void>::failure({ErrorCode::InvalidState, "Expected a public scalar for interpolation"});
    }

    return Result<void>::success();
}

Result<void> require_public_scalar(const VariableValue &value, const VariableReference &reference)
{
    const auto type = value_type(value);
    if (is_resource_type(type))
    {
        auto type_name_result = type_name(type);
        if (auto *error = type_name_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        return Result<void>::failure(binding_error(
            reference.source, "cannot interpolate " + std::string(*type_name_result.value_if()) + " '" +
                                  reference.name + "': expected a public scalar"));
    }

    return Result<void>::success();
}

Result<VariableValue> bind_template(const StringTemplate &value, const Definition &file,
                                    const VariableScope &scope, const BoundImports &imports,
                                    const VariableScope *globals, TemplateBinding mode)
{
    bool concrete = mode == TemplateBinding::Resolve;
    std::string result;
    size_t start = 0;
    for (const auto &[offset, reference] : value.interpolations)
    {
        auto lookup_value_result = lookup_value(file, scope, imports, globals, reference);
        if (auto *error = lookup_value_result.error_if())
        {
            return Result<VariableValue>::failure(std::move(*error));
        }

        const auto substitution = std::move(*lookup_value_result.value_if());
        auto require_public_scalar_result = require_public_scalar(*substitution, reference);
        if (auto *error = require_public_scalar_result.error_if())
        {
            return Result<VariableValue>::failure(std::move(*error));
        }

        if (std::holds_alternative<UnboundInput>(*substitution))
        {
            concrete = false;
        }

        if (concrete)
        {
            if (offset < start || offset > value.literal.size())
            {
                return Result<VariableValue>::failure(
                    {ErrorCode::InvalidState, "Invalid interpolation offset"});
            }

            result.append(value.literal, start, offset - start);
            auto append_scalar_result = append_scalar(result, *substitution);
            if (auto *error = append_scalar_result.error_if())
            {
                return Result<VariableValue>::failure(std::move(*error));
            }

            start = offset;
        }
    }

    if (!concrete)
    {
        return Result<VariableValue>::success(UnboundInput{ValueType::String});
    }

    result.append(value.literal, start, std::string::npos);
    return Result<VariableValue>::success(std::move(result));
}
} // namespace dh::language
