#include "language_binding.hpp"
#include <cstdint>
#include <stdexcept>

namespace dh::language
{
void append_scalar(std::string &text, const VariableValue &value)
{
    switch (value_type(value))
    {
    case ValueType::String:
        text += std::get<std::string>(value);
        break;
    case ValueType::Boolean:
        text += std::get<bool>(value) ? "true" : "false";
        break;
    case ValueType::Integer:
        text += std::to_string(std::get<std::int64_t>(value));
        break;
    case ValueType::Role:
        text += build::role_name(std::get<build::BuildRole>(value));
        break;
    case ValueType::Configuration:
        text += build::configuration_name(std::get<build::BuildConfiguration>(value));
        break;
    case ValueType::Platform:
        text += build::platform_name(std::get<build::TargetPlatform>(value));
        break;
    default:
        throw std::logic_error("Expected a public scalar for interpolation");
    }
}

void require_public_scalar(const VariableValue &value, const VariableReference &reference)
{
    const auto type = value_type(value);
    if (is_resource_type(type))
    {
        binding_error(reference.source, "cannot interpolate " + std::string(type_name(type)) + " '" +
                                            reference.name + "': expected a public scalar");
    }
}

VariableValue bind_template(const StringTemplate &value, const Definition &file, const VariableScope &scope,
                            const BoundImports &imports, const VariableScope *globals, TemplateBinding mode)
{
    bool concrete = mode == TemplateBinding::Resolve;
    std::string result;
    size_t start = 0;
    for (const auto &[offset, reference] : value.interpolations)
    {
        const auto &substitution = lookup_value(file, scope, imports, globals, reference);
        require_public_scalar(substitution, reference);

        if (std::holds_alternative<UnboundInput>(substitution))
        {
            concrete = false;
        }

        if (concrete)
        {
            result.append(value.literal, start, offset - start);
            append_scalar(result, substitution);
            start = offset;
        }
    }

    if (!concrete)
    {
        return UnboundInput{ValueType::String};
    }

    result.append(value.literal, start, std::string::npos);
    return result;
}
} // namespace dh::language
