#include "darkhephy/language/language.hpp"
#include "darkhephy/platform_contracts/legacy/paths.hpp"
#include "language_binding.hpp"
#include "language_inputs.hpp"
#include <stdexcept>
#include <utility>

namespace dh::language
{
namespace
{
void bind_entry(Definition &definition, const std::string &source_file, const FieldReads &reads,
                const BoundImports &imported, const Inputs &inputs)
{
    if (!inputs.explicit_values.empty() || (!inputs.structural && inputs.environment))
    {
        // Validate the lexical default graph even when a higher-priority input supplies its value.
        auto declarations = definition.globals;
        apply_inputs(definition, {.structural = true});
        bind_variables(definition, definition.globals, imported, nullptr, TemplateBinding::Validate);
        definition.globals = std::move(declarations);
        definition.has_unbound_inputs = false;
    }

    apply_inputs(definition, inputs);
    bind_variables(definition, definition.globals, imported);
    for (auto &[name, pipeline] : definition.pipelines)
    {
        bind_variables(definition, pipeline.variables, imported, &definition.globals);
    }

    bind_definition_fields(definition, source_file, reads, imported);
}
} // namespace
} // namespace dh::language

namespace dh
{
Definition parse(std::string_view text, const std::filesystem::path &entry_file, const Inputs &inputs)
{
    language::Imports imports;
    language::FieldReads reads;
    const auto source_file = path_utf8(entry_file);
    auto definition = language::read_entry(text, source_file, imports, reads);
    for (const auto &[name, store] : definition.secret_inputs)
    {
        if (!definition.secret_stores.contains(store.value))
        {
            throw std::invalid_argument(at_source(store.source, "unknown secret store '" + store.value +
                                                                    "' for secret input '" + name + "'"));
        }
    }

    if (definition.edition == DefinitionEdition::Format2)
    {
        const auto imported = language::bind_modules(definition, std::move(imports), entry_file);
        language::bind_entry(definition, source_file, reads, imported, inputs);
    }
    else
    {
        language::apply_inputs(definition, inputs);
    }

    return definition;
}
} // namespace dh
