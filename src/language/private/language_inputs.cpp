#include "language_inputs.hpp"
#include "language_binding.hpp"
#include <darkhephy/syntax/grammar.hpp>
#include <stdexcept>

namespace dh::language
{
using syntax::parse_integer;

namespace
{
std::optional<VariableValue> external_input(const Definition &file, ValueType type, std::string_view text)
{
    switch (type)
    {
    case ValueType::String:
        return std::string(text);
    case ValueType::Boolean:
        if (text == "true" || text == "false")
        {
            return text == "true";
        }

        return {};
    case ValueType::Integer:
        return parse_integer(text);
    case ValueType::Role:
    case ValueType::Configuration:
    case ValueType::Platform:
        return typed_enum(type, text);
    case ValueType::Store:
    case ValueType::Environment:
    case ValueType::Scene:
    case ValueType::ContentPolicy:
        if (text.starts_with('@') && names_resource(file, type, text.substr(1)))
        {
            return ResourceValue{type, std::string(text.substr(1))};
        }

        return {};
    }

    throw std::logic_error("Unknown parameter type");
}

using EnvironmentValues = std::map<std::string, std::optional<std::string>, std::less<>>;

const std::string *environment_value(const Inputs &inputs, EnvironmentValues &environment_values,
                                     const std::string &source)
{
    auto [cached, inserted] = environment_values.try_emplace(source);
    if (inserted)
    {
        cached->second = inputs.environment(source);
    }

    return cached->second ? &*cached->second : nullptr;
}

void apply_input(Definition &file, const Inputs &inputs, const std::string &name, Variable &variable,
                 EnvironmentValues &environment_values)
{
    const auto type = *variable.declared_type;
    const auto explicit_value = inputs.explicit_values.find(name);
    const bool supplied = explicit_value != inputs.explicit_values.end();
    const std::string *value = supplied ? &explicit_value->second : nullptr;
    if (!supplied && variable.environment_source && inputs.environment && !inputs.structural)
    {
        const auto &source = variable.environment_source->value;
        value = environment_value(inputs, environment_values, source);
    }

    if (value)
    {
        variable.value = external_input(file, type, *value);
        if (!variable.value)
        {
            binding_error(variable.source,
                          "invalid input '" + name + "': expected " + std::string(type_name(type)) +
                              (supplied ? "" : " from env(" + variable.environment_source->value + ")"));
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
            binding_error(variable.source, "missing required input '" + name + "'");
        }

        variable.value = UnboundInput{type};
        file.has_unbound_inputs = true;
    }
}
} // namespace

void apply_inputs(Definition &file, const Inputs &inputs)
{
    for (const auto &[name, value] : inputs.explicit_values)
    {
        const auto binding = file.globals.find(name);
        if (binding == file.globals.end() || !binding->second.declared_type)
        {
            throw std::invalid_argument("Unknown public input: " + name);
        }
    }

    EnvironmentValues environment_values;
    for (auto &[name, variable] : file.globals)
    {
        if (variable.declared_type)
        {
            apply_input(file, inputs, name, variable, environment_values);
        }
    }
}
} // namespace dh::language

namespace dh
{
void add_input(decltype(Inputs::explicit_values) &inputs, std::string_view assignment)
{
    const auto delimiter = assignment.find('=');
    const auto name = assignment.substr(0, delimiter);
    if (delimiter == std::string_view::npos || !syntax::valid_identifier(name))
    {
        throw std::invalid_argument("Expected --input NAME=VALUE with a public parameter name");
    }

    if (!inputs.try_emplace(std::string(name), assignment.substr(delimiter + 1)).second)
    {
        throw std::invalid_argument("Duplicate input: " + std::string(name));
    }
}
} // namespace dh
