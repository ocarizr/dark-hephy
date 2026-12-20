#pragma once
#include "darkhephy/language/definition.hpp"
#include <darkhephy/syntax/ast.hpp>

namespace dh::language
{
using syntax::BareInitializer;
using syntax::Initializer;
using syntax::ScalarLiteral;

std::string_view type_name(ValueType type);
std::optional<SecretProvider> secret_provider(std::string_view name);
std::optional<ValueType> parameter_type(std::string_view spelling);
std::optional<VariableValue> typed_enum(ValueType type, std::string_view spelling);
VariableValue lower_scalar(ScalarLiteral value);
ValueType value_type(const VariableValue &value);
void set_initializer(Variable &variable, Located<Initializer> initializer, std::string_view file);
[[noreturn]] void binding_error(const VariableSource &source, std::string_view message);
void require_type(const VariableValue &value, ValueType expected, const VariableSource &source);
} // namespace dh::language
