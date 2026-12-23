#include "entry_parser.hpp"

namespace dh::syntax
{
namespace
{
using Form = EntryValue;

Result<Located<Initializer>> literal(Result<Located<std::string>> text)
{
    if (auto *error = text.error_if())
    {
        return Result<Located<Initializer>>::failure(std::move(*error));
    }

    auto &value = *text.value_if();
    return Result<Located<Initializer>>::success(
        Located<Initializer>{ScalarLiteral{std::move(value.value)}, value.source});
}

Result<Located<Initializer>> identifier(Result<Located<std::string>> text)
{
    if (auto *error = text.error_if())
    {
        return Result<Located<Initializer>>::failure(std::move(*error));
    }

    auto &value = *text.value_if();
    return Result<Located<Initializer>>::success(
        Located<Initializer>{BareInitializer{std::move(value.value)}, value.source});
}

bool accepts_variable(Form form)
{
    return form == Form::StringField || form == Form::ReferenceField || form == Form::BooleanField ||
           form == Form::EnumField || form == Form::ScalarField;
}
} // namespace

Result<Located<Initializer>> EntryParser::variable_read()
{
    const auto diagnose = diagnose_variable_source;
    diagnose_variable_source = true;
    auto variable_reference_result = variable_reference();
    if (auto *error = variable_reference_result.error_if())
    {
        return Result<Located<Initializer>>::failure(std::move(*error));
    }

    auto reference = std::move(*variable_reference_result.value_if());
    diagnose_variable_source = diagnose;
    const auto source = reference.source.span;
    return Result<Located<Initializer>>::success(Located<Initializer>{std::move(reference), source});
}

Result<Located<Initializer>> EntryParser::string_field()
{
    const auto start = location();
    StringTemplate result;
    auto quoted_result = quoted(&result.interpolations);
    if (auto *error = quoted_result.error_if())
    {
        return Result<Located<Initializer>>::failure(std::move(*error));
    }

    result.literal = std::move(*quoted_result.value_if());
    if (result.interpolations.empty())
    {
        return Result<Located<Initializer>>::success(
            Located<Initializer>{ScalarLiteral{std::move(result.literal)}, span(start, SourceToken::String)});
    }

    return Result<Located<Initializer>>::success(
        Located<Initializer>{std::move(result), span(start, SourceToken::StringTemplate)});
}

Result<Located<Initializer>> EntryParser::reference(std::string_view expected)
{
    auto reference_value_result = reference_value(expected);
    if (auto *error = reference_value_result.error_if())
    {
        return Result<Located<Initializer>>::failure(std::move(*error));
    }

    auto result = std::move(*reference_value_result.value_if());
    const auto source = result.source;
    return Result<Located<Initializer>>::success(Located<Initializer>{std::move(result), source});
}

bool EntryParser::has_variable(Form form)
{
    return accepts_variable(form) && explicit_values() && remaining().starts_with('$');
}

Result<Located<Initializer>> EntryParser::parse_value(Form form, std::string_view expected)
{
    if (has_variable(form))
    {
        return variable_read();
    }

    switch (form)
    {
    case Form::Identifier: {
        return identifier(identifier_value(expected));
    }
    case Form::LegacyIdentifier:
        return legacy_identifier();
    case Form::Literal:
        return literal(string_value());
    case Form::StringField: {
        return string_field();
    }
    case Form::Reference:
    case Form::ReferenceField: {
        return reference(expected);
    }
    case Form::Boolean:
    case Form::BooleanField:
        return boolean_field();
    case Form::EnumField:
        return explicit_values() ? identifier(identifier_value(expected)) : literal(string_value());
    case Form::Initializer:
    case Form::ScalarField: {
        return read_initializer();
    }
    }

    return Result<Located<Initializer>>::failure({ErrorCode::InvalidState, "Unknown entry value form"});
}

Result<Located<Initializer>> EntryParser::legacy_identifier()
{
    const auto start = location();
    auto word_result = word();
    if (auto *error = word_result.error_if())
    {
        return Result<Located<Initializer>>::failure(std::move(*error));
    }

    return Result<Located<Initializer>>::success(Located<Initializer>{
        BareInitializer{std::move(*word_result.value_if())}, span(start, SourceToken::Identifier)});
}

Result<Located<Initializer>> EntryParser::boolean_field()
{
    auto boolean = boolean_value();
    if (auto *error = boolean.error_if())
    {
        return Result<Located<Initializer>>::failure(std::move(*error));
    }

    const auto &value = *boolean.value_if();
    return Result<Located<Initializer>>::success(
        Located<Initializer>{ScalarLiteral{value.value}, value.source});
}

Result<void> EntryParser::array(EntryNode &node, Form form, std::string_view expected)
{
    const auto start = location();
    auto expect_value_delimiter_result = expect_value_delimiter("[", expected);
    if (auto *error = expect_value_delimiter_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (form == Form::Literal && remaining().starts_with(']'))
    {
        return Result<void>::failure(fail("content policy path list must be nonempty", start));
    }

    const auto element_expected = form == Form::ReferenceField ? "a scene reference" : "";
    std::vector<Located<Initializer>> elements;
    if (!remaining().starts_with(']'))
    {
        auto parse_value_2_result = parse_value(form, element_expected);
        if (auto *error = parse_value_2_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        elements.push_back(std::move(*parse_value_2_result.value_if()));
        while (remaining().starts_with(','))
        {
            auto expect_2_result = expect(",");
            if (auto *error = expect_2_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            auto parse_value_result = parse_value(form, element_expected);
            if (auto *error = parse_value_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            elements.push_back(std::move(*parse_value_result.value_if()));
        }
    }

    auto expect_result = expect("]");
    if (auto *error = expect_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    for (auto &element : elements)
    {
        auto &child = append(node, EntryKind::Element, element.source);
        child.value = std::move(element);
    }

    node.extent = explicit_values() ? span(start, SourceToken::Array) : node.source;

    return Result<void>::success();
}
} // namespace dh::syntax
