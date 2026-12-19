#pragma once
#include "definition.hpp"
#include <darkhephy/syntax/entry.hpp>

namespace dh::syntax
{
struct ModuleImport
{
    std::filesystem::path path;
    VariableSource source;
};

using Imports = std::map<std::string, ModuleImport, std::less<>>;
using FieldReads = std::map<size_t, std::variant<VariableReference, StringTemplate>>;

std::string_view type_name(ValueType type);
std::optional<SecretProvider> secret_provider(std::string_view name);
std::optional<ValueType> parameter_type(std::string_view spelling);
std::optional<VariableValue> typed_enum(ValueType type, std::string_view spelling);
VariableValue lower_scalar(ScalarLiteral value);
void set_initializer(Variable &variable, Located<Initializer> initializer, std::string_view file);

void read_module_declarations(std::string_view text, std::string_view file, VariableScope &scope,
                              Imports &imports);

Definition read_entry(std::string_view text, std::string_view file, Imports &imports, FieldReads &reads);
} // namespace dh::syntax
