#pragma once
#include "entry_binding.hpp"

namespace dh::language
{
using BoundImports = std::map<std::string, const VariableScope *, std::less<>>;
enum class TemplateBinding
{
    Validate,
    Resolve,
};

bool is_resource_type(ValueType type);
bool names_resource(const Definition &file, ValueType kind, std::string_view name);
Result<ResourceValue> bind_resource(const Definition &file, std::string name,
                                    std::optional<ValueType> expected, const VariableSource &source);
Result<const VariableValue *> lookup_value(const Definition &file, const VariableScope &scope,
                                           const BoundImports &imports, const VariableScope *globals,
                                           const VariableReference &reference);
Result<void> append_scalar(std::string &text, const VariableValue &value);
Result<void> require_public_scalar(const VariableValue &value, const VariableReference &reference);
Result<VariableValue> bind_template(const StringTemplate &value, const Definition &file,
                                    const VariableScope &scope, const BoundImports &imports,
                                    const VariableScope *globals, TemplateBinding mode);
Result<void> bind_variables(const Definition &file, VariableScope &scope, const BoundImports &imports,
                            const VariableScope *globals = nullptr,
                            TemplateBinding mode = TemplateBinding::Resolve);
Result<BoundImports> bind_modules(Definition &definition, Imports entry_imports,
                                  const std::filesystem::path &entry);
Result<void> bind_definition_fields(Definition &file, const std::string &source_file, const FieldReads &reads,
                                    const BoundImports &imports);
} // namespace dh::language
