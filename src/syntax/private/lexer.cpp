#include <algorithm>
#include <cctype>
#include <charconv>
#include <darkhephy/syntax/lexer.hpp>
#include <stdexcept>
#include <utility>

namespace dh::syntax
{
namespace
{
constexpr std::string_view engine_default_reference = "engine.default";
constexpr std::string_view interpolation_opener = "${";
constexpr std::string_view definition_punctuation = "{}[]=,()\"";

bool ascii_lower(char c)
{
    return c >= 'a' && c <= 'z';
}

bool ascii_digit(char c)
{
    return c >= '0' && c <= '9';
}

bool identifier_tail(char c)
{
    return ascii_lower(c) || ascii_digit(c) || c == '_';
}

bool definition_space(std::string_view text)
{
    return text.starts_with(' ') || text.starts_with('\t') || text.starts_with('\n') ||
           text.starts_with("\r\n");
}

bool token_boundary(std::string_view text)
{
    return text.empty() || definition_space(text) || text.starts_with('#') ||
           definition_punctuation.find(text.front()) != std::string_view::npos;
}

std::string_view token_name(SourceToken kind)
{
    switch (kind)
    {
    case SourceToken::Identifier:
        return "an identifier";
    case SourceToken::String:
        return "a string";
    case SourceToken::Reference:
        return "a reference";
    case SourceToken::VariableReference:
        return "a variable reference";
    case SourceToken::StringTemplate:
        return "a string template";
    case SourceToken::UnboundInput:
        return "an unbound input";
    case SourceToken::Boolean:
        return "a boolean";
    case SourceToken::Integer:
        return "an integer";
    case SourceToken::Array:
        return "an array";
    case SourceToken::Object:
        return "an object";
    case SourceToken::End:
        return "end of input";
    case SourceToken::Other:
    case SourceToken::Unspecified:
        return "unexpected syntax";
    }

    throw std::logic_error("Unknown source token");
}

} // namespace

bool valid_identifier(std::string_view token)
{
    return !token.empty() && ascii_lower(token.front()) && std::ranges::all_of(token, identifier_tail);
}

std::optional<std::int64_t> parse_integer(std::string_view token)
{
    if (token.empty())
    {
        return {};
    }

    const auto digits = token.starts_with('-') ? token.substr(1) : token;
    std::int64_t integer{};
    const auto end = token.data() + token.size();
    const auto [next, error] = std::from_chars(token.data(), end, integer);
    if (error != std::errc{} || next != end || (digits.size() > 1 && digits.starts_with('0')))
    {
        return {};
    }

    return integer;
}

std::string_view Lexer::bare_token()
{
    const auto text = remaining();
    size_t length = 0;
    while (!token_boundary(text.substr(length)) &&
           (explicit_values() || !std::isspace(static_cast<unsigned char>(text[length]))))
    {
        ++length;
    }

    return text.substr(0, length);
}

VariableReference Lexer::named_reference(std::string_view token, SourceLocation source,
                                         std::string_view error)
{
    const auto dot = token.find('.');
    auto name = token;
    std::string_view alias;
    if (dot != std::string_view::npos)
    {
        alias = token.substr(0, dot);
        name = token.substr(dot + 1);
    }

    if (!valid_identifier(name) || (dot != std::string_view::npos && !valid_identifier(alias)))
    {
        variable_error(std::string(error), source);
    }

    return {std::string(alias), std::string(name), {source, std::string(source_file)}};
}

VariableReference Lexer::variable_reference()
{
    const auto start = location();
    const auto token = bare_token().substr(1);
    offset += 1 + token.size();
    return named_reference(token, span(start, SourceToken::VariableReference),
                           "invalid variable reference: expected $name or $alias.name");
}

VariableReference Lexer::interpolation()
{
    const SourceLocation start{offset + 1};
    offset += interpolation_opener.size();
    const auto text = input.substr(offset);
    const auto end = text.find_first_of("}\"\r\n");
    if (end == std::string_view::npos || text[end] != '}')
    {
        variable_error("unclosed interpolation: expected '}'", start);
    }

    offset += end + 1;
    return named_reference(text.substr(0, end), span(start, SourceToken::StringTemplate),
                           "invalid interpolation: expected ${name} or ${alias.name}");
}

std::int64_t Lexer::integer_literal(std::string_view token)
{
    const auto integer = parse_integer(token);
    if (!integer)
    {
        fail("invalid integer literal");
    }

    return *integer;
}

SourceToken Lexer::value_kind(bool validate_integer)
{
    const auto text = remaining();
    if (text.empty())
    {
        return SourceToken::End;
    }

    if (text.starts_with('['))
    {
        return SourceToken::Array;
    }

    if (text.starts_with('{'))
    {
        return SourceToken::Object;
    }

    if (text.starts_with('"'))
    {
        return SourceToken::String;
    }

    if (text.starts_with('@'))
    {
        return SourceToken::Reference;
    }

    if (text.starts_with('$'))
    {
        return SourceToken::VariableReference;
    }

    return bare_kind(validate_integer);
}

SourceToken Lexer::bare_kind(bool validate_integer)
{
    const auto token = bare_token();
    if (token == "true" || token == "false")
    {
        return SourceToken::Boolean;
    }

    if (!token.empty() && (ascii_digit(token.front()) || token.front() == '-'))
    {
        if (validate_integer)
        {
            integer_literal(token);
        }

        return SourceToken::Integer;
    }

    if (!token.empty() && (ascii_lower(token.front()) || (token.front() >= 'A' && token.front() <= 'Z')))
    {
        return SourceToken::Identifier;
    }

    return SourceToken::Other;
}

[[noreturn]] void Lexer::wrong_type(std::string_view expected)
{
    const auto start = location();
    const auto kind = value_kind();
    const auto message = "expected " + std::string(expected) + ", got " + std::string(token_name(kind));
    if (kind == SourceToken::VariableReference)
    {
        variable_error(message, start);
    }

    fail(message, start);
}

Located<std::string> Lexer::identifier_value(std::string_view expected)
{
    const auto start = location();
    const auto token = bare_token();
    if (!valid_identifier(token))
    {
        if (value_kind() == SourceToken::Identifier)
        {
            fail("expected " + std::string(expected) + ", got an invalid identifier", start);
        }

        wrong_type(expected);
    }

    offset += token.size();
    return {std::string(token), span(start, SourceToken::Identifier)};
}

Located<std::string> Lexer::string_value()
{
    const auto start = location();
    auto value = quoted();
    return {std::move(value), span(start, SourceToken::String)};
}

Located<std::string> Lexer::reference_value(std::string_view expected)
{
    if (!explicit_values())
    {
        return string_value();
    }

    const auto start = location();
    if (!remaining().starts_with('@'))
    {
        wrong_type(expected);
    }

    const auto token = bare_token().substr(1);
    if (token != engine_default_reference && !valid_identifier(token))
    {
        fail("invalid reference: expected @ followed by a name or " + std::string(engine_default_reference),
             start);
    }

    offset += 1 + token.size();
    return {std::string(token), span(start, SourceToken::Reference)};
}

std::string_view Lexer::remaining()
{
    while (offset < input.size())
    {
        if (allow_comments && input[offset] == '#')
        {
            while (offset < input.size() && input[offset] != '\n' &&
                   (!explicit_values() || input[offset] != '\r'))
            {
                ++offset;
            }
        }
        else if (explicit_values() ? definition_space(input.substr(offset))
                                   : std::isspace(static_cast<unsigned char>(input[offset])))
        {
            ++offset;
        }
        else
        {
            break;
        }
    }

    return input.substr(offset);
}

std::string Lexer::word()
{
    if (explicit_values())
    {
        return identifier_value("an identifier").value;
    }

    remaining();
    auto start = offset;
    while (offset < input.size() &&
           (std::islower(static_cast<unsigned char>(input[offset])) ||
            std::isdigit(static_cast<unsigned char>(input[offset])) || input[offset] == '_'))
    {
        ++offset;
    }

    if (offset == start || !std::islower(static_cast<unsigned char>(input[start])))
    {
        fail("expected identifier");
    }

    return std::string(input.substr(start, offset - start));
}

void Lexer::expect(std::string_view token)
{
    if (!remaining().starts_with(token))
    {
        fail("expected " + std::string(token));
    }

    offset += token.size();
    if (std::isalnum(static_cast<unsigned char>(token.back())) && offset < input.size() &&
        (std::isalnum(static_cast<unsigned char>(input[offset])) || input[offset] == '_'))
    {
        fail("missing token boundary");
    }
}

void Lexer::expect_value_delimiter(std::string_view delimiter, std::string_view expected)
{
    if (explicit_values() && !remaining().starts_with(delimiter))
    {
        wrong_type(expected);
    }

    expect(delimiter);
}

std::string Lexer::quoted(std::vector<Interpolation> *interpolations)
{
    if (!remaining().starts_with('"'))
    {
        if (explicit_values())
        {
            wrong_type("a string");
        }

        fail("expected a string");
    }

    ++offset;
    std::string value;
    while (offset < input.size())
    {
        const SourceLocation start{offset + 1};
        if (explicit_values() && input.substr(offset).starts_with(interpolation_opener))
        {
            if (!interpolations)
            {
                variable_error(R"(expected a literal string; use \${ for literal text)", start);
            }

            interpolations->push_back({value.size(), interpolation()});
            continue;
        }

        const char c = input[offset++];
        if (c == '"')
        {
            return value;
        }

        if (static_cast<unsigned char>(c) < 32)
        {
            fail("control character in string", explicit_values() ? start : SourceLocation{offset + 1});
        }

        if (c == '\\')
        {
            read_escape(value, start);
            continue;
        }

        value += c;
    }

    fail("unterminated string");
}

void Lexer::read_escape(std::string &value, SourceLocation start)
{
    if (explicit_values() && input.substr(offset).starts_with(interpolation_opener))
    {
        value += interpolation_opener;
        offset += interpolation_opener.size();
        return;
    }

    if (offset == input.size() || (input[offset] != '\\' && input[offset] != '"' && input[offset] != '/'))
    {
        fail("unsupported string escape",
             explicit_values() && offset < input.size() ? start : SourceLocation{offset + 1});
    }

    value += input[offset++];
}

Located<bool> Lexer::boolean_value()
{
    const auto start = location();
    if (explicit_values() && value_kind() != SourceToken::Boolean)
    {
        wrong_type("a boolean");
    }

    const bool enabled = remaining().starts_with("true");
    if (!enabled && !remaining().starts_with("false"))
    {
        fail("expected a boolean", start);
    }

    expect(enabled ? "true" : "false");
    return {enabled, span(start, SourceToken::Boolean)};
}
} // namespace dh::syntax
