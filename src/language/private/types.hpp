#pragma once
#include <language/definition.hpp>
#include <syntax/ast.hpp>

namespace dh::language
{
using syntax::BareInitializer;
using syntax::Initializer;
using syntax::ScalarLiteral;

Result<std::string_view> type_name(ValueType type);
std::optional<SecretProvider> secret_provider(std::string_view name);
std::optional<ValueType> parameter_type(std::string_view spelling);
Result<std::optional<VariableValue>> typed_enum(ValueType type, std::string_view spelling);
VariableValue lower_scalar(ScalarLiteral value);
ValueType value_type(const VariableValue &value);
Result<void> set_initializer(Variable &variable, Located<Initializer> initializer, std::string_view file);
Error binding_error(const VariableSource &source, std::string_view message);
Result<void> require_type(const VariableValue &value, ValueType expected, const VariableSource &source);
} // namespace dh::language
