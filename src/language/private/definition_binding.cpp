#include "binding_context.hpp"
#include "inputs.hpp"
#include <language/definition_binding.hpp>
#include <platform_contracts/paths.hpp>
#include <utility>

namespace dh::language
{
namespace
{
Result<void> bind_entry(Definition &definition, const std::string &source_file, const FieldReads &reads,
                        const BoundImports &imported, const Inputs &inputs)
{
    if (!inputs.explicit_values.empty() || (!inputs.structural && inputs.environment))
    {
        // Validate the lexical default graph even when a higher-priority input supplies its value.
        auto declarations = definition.globals;
        auto apply_inputs_2_result = apply_inputs(definition, {.structural = true});
        if (auto *error = apply_inputs_2_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto bind_variables_3_result =
            bind_variables(definition, definition.globals, imported, nullptr, TemplateBinding::Validate);
        if (auto *error = bind_variables_3_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        definition.globals = std::move(declarations);
        definition.has_unbound_inputs = false;
    }

    auto apply_inputs_result = apply_inputs(definition, inputs);
    if (auto *error = apply_inputs_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto bind_variables_2_result = bind_variables(definition, definition.globals, imported);
    if (auto *error = bind_variables_2_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    for (auto &[name, pipeline] : definition.pipelines)
    {
        auto bind_variables_result =
            bind_variables(definition, pipeline.variables, imported, &definition.globals);
        if (auto *error = bind_variables_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    auto bind_definition_fields_result = bind_definition_fields(definition, source_file, reads, imported);
    if (auto *error = bind_definition_fields_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::success();
}
} // namespace
} // namespace dh::language

namespace dh
{
Result<Definition> parse(std::string_view text, const std::filesystem::path &entry_file, const Inputs &inputs)
{
    language::Imports imports;
    language::FieldReads reads;
    auto displayed = platform::path_to_utf8(entry_file);
    if (auto *error = displayed.error_if())
    {
        return Result<Definition>::failure(std::move(*error));
    }

    const auto &source_file = *displayed.value_if();
    auto read_entry_result = language::read_entry(text, source_file, imports, reads);
    if (auto *error = read_entry_result.error_if())
    {
        return Result<Definition>::failure(std::move(*error));
    }

    auto definition = std::move(*read_entry_result.value_if());
    for (const auto &[name, store] : definition.secret_inputs)
    {
        if (!definition.secret_stores.contains(store.value))
        {
            return Result<Definition>::failure(
                {ErrorCode::InvalidInput, at_source(store.source, "unknown secret store '" + store.value +
                                                                      "' for secret input '" + name + "'")});
        }
    }

    if (definition.edition == DefinitionEdition::Format2)
    {
        auto bind_modules_result = language::bind_modules(definition, std::move(imports), entry_file);
        if (auto *error = bind_modules_result.error_if())
        {
            return Result<Definition>::failure(std::move(*error));
        }

        const auto imported = std::move(*bind_modules_result.value_if());
        auto bind_entry_result = language::bind_entry(definition, source_file, reads, imported, inputs);
        if (auto *error = bind_entry_result.error_if())
        {
            return Result<Definition>::failure(std::move(*error));
        }
    }
    else
    {
        auto apply_inputs_result = language::apply_inputs(definition, inputs);
        if (auto *error = apply_inputs_result.error_if())
        {
            return Result<Definition>::failure(std::move(*error));
        }
    }

    return Result<Definition>::success(std::move(definition));
}
} // namespace dh
