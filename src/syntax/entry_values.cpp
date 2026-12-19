#include "entry_parser.hpp"

namespace dh::syntax
{
namespace
{
using Form = EntryValue;

Located<Initializer> literal(Located<std::string> text)
{
    return {ScalarLiteral{std::move(text.value)}, text.source};
}

Located<Initializer> identifier(Located<std::string> text)
{
    return {BareInitializer{std::move(text.value)}, text.source};
}

bool accepts_variable(Form form)
{
    return form == Form::StringField || form == Form::ReferenceField || form == Form::BooleanField ||
           form == Form::EnumField || form == Form::ScalarField;
}
} // namespace

Located<Initializer> EntryParser::variable_read()
{
    const auto diagnose = diagnose_variable_source;
    diagnose_variable_source = true;
    auto reference = variable_reference();
    diagnose_variable_source = diagnose;
    const auto source = reference.source.span;
    return {std::move(reference), source};
}

Located<Initializer> EntryParser::string_field()
{
    const auto start = location();
    StringTemplate result;
    result.literal = quoted(&result.interpolations);
    if (result.interpolations.empty())
    {
        return {ScalarLiteral{std::move(result.literal)}, span(start, SourceToken::String)};
    }

    return {std::move(result), span(start, SourceToken::StringTemplate)};
}

Located<Initializer> EntryParser::reference(std::string_view expected)
{
    auto result = reference_value(expected);
    const auto source = result.source;
    return {std::move(result), source};
}

bool EntryParser::has_variable(Form form)
{
    return accepts_variable(form) && explicit_values() && remaining().starts_with('$');
}

Located<Initializer> EntryParser::parse_value(Form form, std::string_view expected)
{
    if (has_variable(form))
    {
        return variable_read();
    }

    switch (form)
    {
    case Form::Identifier:
        return identifier(identifier_value(expected));
    case Form::LegacyIdentifier: {
        const auto start = location();
        auto spelling = word();
        return {BareInitializer{std::move(spelling)}, span(start, SourceToken::Identifier)};
    }
    case Form::Literal:
        return literal(string_value());
    case Form::StringField:
        return string_field();
    case Form::Reference:
    case Form::ReferenceField:
        return reference(expected);
    case Form::Boolean:
    case Form::BooleanField: {
        const auto value = boolean_value();
        return {ScalarLiteral{value.value}, value.source};
    }
    case Form::EnumField:
        return explicit_values() ? identifier(identifier_value(expected)) : literal(string_value());
    case Form::Initializer:
    case Form::ScalarField:
        return read_initializer();
    }

    throw std::logic_error("Unknown entry value form");
}

void EntryParser::array(EntryNode &node, Form form, std::string_view expected)
{
    const auto start = location();
    expect_value_delimiter("[", expected);
    if (form == Form::Literal && remaining().starts_with(']'))
    {
        fail("content policy path list must be nonempty", start);
    }

    const auto element_expected = form == Form::ReferenceField ? "a scene reference" : "";
    auto elements = array_elements([&] { return parse_value(form, element_expected); });
    for (auto &element : elements)
    {
        auto &child = append(node, EntryKind::Element, element.source);
        child.value = std::move(element);
    }

    node.extent = explicit_values() ? span(start, SourceToken::Array) : node.source;
}
} // namespace dh::syntax
