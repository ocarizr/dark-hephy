#include "inputs.hpp"
#include "binding_context.hpp"
#include <syntax/grammar.hpp>

namespace dh::language
{
using syntax::parse_integer;

namespace
{
Result<std::optional<VariableValue>> external_input(const Definition &file, ValueType type,
                                                    std::string_view text)
{
    switch (type)
    {
    case ValueType::String:
        return Result<std::optional<VariableValue>>::success(std::optional<VariableValue>{std::string(text)});
    case ValueType::Boolean:
        if (text == "true" || text == "false")
        {
            return Result<std::optional<VariableValue>>::success(
                std::optional<VariableValue>{text == "true"});
        }

        return Result<std::optional<VariableValue>>::success(std::optional<VariableValue>{});
    case ValueType::Integer:
        return Result<std::optional<VariableValue>>::success(
            std::optional<VariableValue>{parse_integer(text)});
    case ValueType::Role:
    case ValueType::Configuration:
    case ValueType::Platform: {
        return typed_enum(type, text);
    }
    case ValueType::Store:
    case ValueType::Environment:
    case ValueType::Scene:
    case ValueType::ContentPolicy:
        if (text.starts_with('@') && names_resource(file, type, text.substr(1)))
        {
            return Result<std::optional<VariableValue>>::success(
                std::optional<VariableValue>{ResourceValue{type, std::string(text.substr(1))}});
        }

        return Result<std::optional<VariableValue>>::success(std::optional<VariableValue>{});
    }

    return Result<std::optional<VariableValue>>::failure({ErrorCode::InvalidState, "Unknown parameter type"});
}

using EnvironmentValues = std::map<std::string, std::optional<std::string>, std::less<>>;

Result<const std::string *> environment_value(const Inputs &inputs, EnvironmentValues &environment_values,
                                              const std::string &source)
{
    auto [cached, inserted] = environment_values.try_emplace(source);
    if (inserted)
    {
        auto observed = inputs.environment(source);
        if (auto *error = observed.error_if())
        {
            return Result<const std::string *>::failure(std::move(*error));
        }

        cached->second = std::move(*observed.value_if());
    }

    return Result<const std::string *>::success(cached->second ? &*cached->second : nullptr);
}

Result<const std::string *> implicit_input(const Inputs &inputs, const Variable &variable,
                                           EnvironmentValues &cache)
{
    if (variable.environment_source && inputs.environment && !inputs.structural)
    {
        return environment_value(inputs, cache, variable.environment_source->value);
    }

    return Result<const std::string *>::success(nullptr);
}

Result<void> apply_input(Definition &file, const Inputs &inputs, const std::string &name, Variable &variable,
                         EnvironmentValues &environment_values)
{
    const auto type = *variable.declared_type;
    const auto explicit_value = inputs.explicit_values.find(name);
    const bool supplied = explicit_value != inputs.explicit_values.end();
    const std::string *value = supplied ? &explicit_value->second : nullptr;
    if (!supplied)
    {
        auto observed = implicit_input(inputs, variable, environment_values);
        if (auto *error = observed.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        value = *observed.value_if();
    }

    if (value)
    {
        auto external_input_result = external_input(file, type, *value);
        if (auto *error = external_input_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        variable.value = std::move(*external_input_result.value_if());
        if (!variable.value)
        {
            auto type_name_result = type_name(type);
            if (auto *error = type_name_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            return Result<void>::failure(binding_error(
                variable.source,
                "invalid input '" + name + "': expected " + std::string(*type_name_result.value_if()) +
                    (supplied ? "" : " from env(" + variable.environment_source->value + ")")));
        }

        variable.reference.reset();
        variable.resource_literal.reset();
        variable.string_template.reset();
    }
    else if (!variable.value && !variable.reference && !variable.resource_literal &&
             !variable.string_template)
    {
        if (!inputs.structural)
        {
            return Result<void>::failure(
                binding_error(variable.source, "missing required input '" + name + "'"));
        }

        variable.value = UnboundInput{type};
        file.has_unbound_inputs = true;
    }

    return Result<void>::success();
}
} // namespace

Result<void> apply_inputs(Definition &file, const Inputs &inputs)
{
    for (const auto &[name, value] : inputs.explicit_values)
    {
        const auto binding = file.globals.find(name);
        if (binding == file.globals.end() || !binding->second.declared_type)
        {
            return Result<void>::failure({ErrorCode::InvalidInput, "Unknown public input: " + name});
        }
    }

    EnvironmentValues environment_values;
    for (auto &[name, variable] : file.globals)
    {
        if (variable.declared_type)
        {
            auto apply_input_result = apply_input(file, inputs, name, variable, environment_values);
            if (auto *error = apply_input_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
    }

    return Result<void>::success();
}
} // namespace dh::language

namespace dh
{
Result<void> add_input(decltype(Inputs::explicit_values) &inputs, std::string_view assignment)
{
    const auto delimiter = assignment.find('=');
    const auto name = assignment.substr(0, delimiter);
    if (delimiter == std::string_view::npos || !syntax::valid_identifier(name))
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, "Expected --input NAME=VALUE with a public parameter name"});
    }

    if (!inputs.try_emplace(std::string(name), assignment.substr(delimiter + 1)).second)
    {
        return Result<void>::failure({ErrorCode::InvalidInput, "Duplicate input: " + std::string(name)});
    }

    return Result<void>::success();
}
} // namespace dh
