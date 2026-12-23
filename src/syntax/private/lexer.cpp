#include <algorithm>
#include <cctype>
#include <charconv>
#include <syntax/lexer.hpp>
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

Result<std::string_view> token_name(SourceToken kind)
{
    switch (kind)
    {
    case SourceToken::Identifier:
        return Result<std::string_view>::success("an identifier");
    case SourceToken::String:
        return Result<std::string_view>::success("a string");
    case SourceToken::Reference:
        return Result<std::string_view>::success("a reference");
    case SourceToken::VariableReference:
        return Result<std::string_view>::success("a variable reference");
    case SourceToken::StringTemplate:
        return Result<std::string_view>::success("a string template");
    case SourceToken::UnboundInput:
        return Result<std::string_view>::success("an unbound input");
    case SourceToken::Boolean:
        return Result<std::string_view>::success("a boolean");
    case SourceToken::Integer:
        return Result<std::string_view>::success("an integer");
    case SourceToken::Array:
        return Result<std::string_view>::success("an array");
    case SourceToken::Object:
        return Result<std::string_view>::success("an object");
    case SourceToken::End:
        return Result<std::string_view>::success("end of input");
    case SourceToken::Other:
    case SourceToken::Unspecified:
        return Result<std::string_view>::success("unexpected syntax");
    }

    return Result<std::string_view>::failure({ErrorCode::InvalidState, "Unknown source token"});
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

Result<VariableReference> Lexer::named_reference(std::string_view token, SourceLocation source,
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
        return Result<VariableReference>::failure(variable_error(std::string(error), source));
    }

    return Result<VariableReference>::success(
        VariableReference{std::string(alias), std::string(name), {source, std::string(source_file)}});
}

Result<VariableReference> Lexer::variable_reference()
{
    const auto start = location();
    const auto bare = bare_token();
    if (!bare.starts_with('$'))
    {
        return Result<VariableReference>::failure(wrong_type("a variable reference"));
    }

    const auto token = bare.substr(1);
    offset += 1 + token.size();
    return named_reference(token, span(start, SourceToken::VariableReference),
                           "invalid variable reference: expected $name or $alias.name");
}

Result<VariableReference> Lexer::interpolation()
{
    const SourceLocation start{offset + 1};
    offset += interpolation_opener.size();
    const auto text = input.substr(offset);
    const auto end = text.find_first_of("}\"\r\n");
    if (end == std::string_view::npos || text[end] != '}')
    {
        return Result<VariableReference>::failure(
            variable_error("unclosed interpolation: expected '}'", start));
    }

    offset += end + 1;
    return named_reference(text.substr(0, end), span(start, SourceToken::StringTemplate),
                           "invalid interpolation: expected ${name} or ${alias.name}");
}

Result<std::int64_t> Lexer::integer_literal(std::string_view token)
{
    const auto integer = parse_integer(token);
    if (!integer)
    {
        return Result<std::int64_t>::failure(fail("invalid integer literal"));
    }

    return Result<std::int64_t>::success(*integer);
}

Result<SourceToken> Lexer::value_kind(bool validate_integer)
{
    const auto text = remaining();
    if (text.empty())
    {
        return Result<SourceToken>::success(SourceToken::End);
    }

    if (text.starts_with('['))
    {
        return Result<SourceToken>::success(SourceToken::Array);
    }

    if (text.starts_with('{'))
    {
        return Result<SourceToken>::success(SourceToken::Object);
    }

    if (text.starts_with('"'))
    {
        return Result<SourceToken>::success(SourceToken::String);
    }

    if (text.starts_with('@'))
    {
        return Result<SourceToken>::success(SourceToken::Reference);
    }

    if (text.starts_with('$'))
    {
        return Result<SourceToken>::success(SourceToken::VariableReference);
    }

    return bare_kind(validate_integer);
}

Result<SourceToken> Lexer::bare_kind(bool validate_integer)
{
    const auto token = bare_token();
    if (token == "true" || token == "false")
    {
        return Result<SourceToken>::success(SourceToken::Boolean);
    }

    if (!token.empty() && (ascii_digit(token.front()) || token.front() == '-'))
    {
        if (validate_integer)
        {
            auto integer_literal_result = integer_literal(token);
            if (auto *error = integer_literal_result.error_if())
            {
                return Result<SourceToken>::failure(std::move(*error));
            }
        }

        return Result<SourceToken>::success(SourceToken::Integer);
    }

    if (!token.empty() && (ascii_lower(token.front()) || (token.front() >= 'A' && token.front() <= 'Z')))
    {
        return Result<SourceToken>::success(SourceToken::Identifier);
    }

    return Result<SourceToken>::success(SourceToken::Other);
}

Error Lexer::wrong_type(std::string_view expected)
{
    const auto start = location();
    auto kind_result = value_kind();
    if (auto *error = kind_result.error_if())
    {
        return std::move(*error);
    }

    const auto kind = *kind_result.value_if();
    auto description = token_name(kind);
    if (auto *error = description.error_if())
    {
        return std::move(*error);
    }

    const auto message =
        "expected " + std::string(expected) + ", got " + std::string(*description.value_if());
    return kind == SourceToken::VariableReference ? variable_error(message, start) : fail(message, start);
}

Result<Located<std::string>> Lexer::identifier_value(std::string_view expected)
{
    const auto start = location();
    const auto token = bare_token();
    if (!valid_identifier(token))
    {
        auto value_kind_result = value_kind();
        if (auto *error = value_kind_result.error_if())
        {
            return Result<Located<std::string>>::failure(std::move(*error));
        }

        if (std::move(*value_kind_result.value_if()) == SourceToken::Identifier)
        {
            return Result<Located<std::string>>::failure(
                fail("expected " + std::string(expected) + ", got an invalid identifier", start));
        }

        return Result<Located<std::string>>::failure(wrong_type(expected));
    }

    offset += token.size();
    return Result<Located<std::string>>::success(
        Located<std::string>{std::string(token), span(start, SourceToken::Identifier)});
}

Result<Located<std::string>> Lexer::string_value()
{
    const auto start = location();
    auto quoted_result = quoted();
    if (auto *error = quoted_result.error_if())
    {
        return Result<Located<std::string>>::failure(std::move(*error));
    }

    auto value = std::move(*quoted_result.value_if());
    return Result<Located<std::string>>::success(
        Located<std::string>{std::move(value), span(start, SourceToken::String)});
}

Result<Located<std::string>> Lexer::reference_value(std::string_view expected)
{
    if (!explicit_values())
    {
        return string_value();
    }

    const auto start = location();
    if (!remaining().starts_with('@'))
    {
        return Result<Located<std::string>>::failure(wrong_type(expected));
    }

    const auto token = bare_token().substr(1);
    if (token != engine_default_reference && !valid_identifier(token))
    {
        return Result<Located<std::string>>::failure(fail(
            "invalid reference: expected @ followed by a name or " + std::string(engine_default_reference),
            start));
    }

    offset += 1 + token.size();
    return Result<Located<std::string>>::success(
        Located<std::string>{std::string(token), span(start, SourceToken::Reference)});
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

Result<std::string> Lexer::word()
{
    if (explicit_values())
    {
        auto identifier_value_result = identifier_value("an identifier");
        if (auto *error = identifier_value_result.error_if())
        {
            return Result<std::string>::failure(std::move(*error));
        }

        return Result<std::string>::success((std::move(*identifier_value_result.value_if())).value);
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
        return Result<std::string>::failure(fail("expected identifier"));
    }

    return Result<std::string>::success(std::string(input.substr(start, offset - start)));
}

Result<void> Lexer::expect(std::string_view token)
{
    if (!remaining().starts_with(token))
    {
        return Result<void>::failure(fail("expected " + std::string(token)));
    }

    offset += token.size();
    if (std::isalnum(static_cast<unsigned char>(token.back())) && offset < input.size() &&
        (std::isalnum(static_cast<unsigned char>(input[offset])) || input[offset] == '_'))
    {
        return Result<void>::failure(fail("missing token boundary"));
    }

    return Result<void>::success();
}

Result<void> Lexer::expect_value_delimiter(std::string_view delimiter, std::string_view expected)
{
    if (explicit_values() && !remaining().starts_with(delimiter))
    {
        return Result<void>::failure(wrong_type(expected));
    }

    auto expect_result = expect(delimiter);
    if (auto *error = expect_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::success();
}

Result<std::string> Lexer::quoted(std::vector<Interpolation> *interpolations)
{
    if (!remaining().starts_with('"'))
    {
        if (explicit_values())
        {
            return Result<std::string>::failure(wrong_type("a string"));
        }

        return Result<std::string>::failure(fail("expected a string"));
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
                return Result<std::string>::failure(
                    variable_error(R"(expected a literal string; use \${ for literal text)", start));
            }

            auto interpolation_result = interpolation();
            if (auto *error = interpolation_result.error_if())
            {
                return Result<std::string>::failure(std::move(*error));
            }

            interpolations->push_back({value.size(), std::move(*interpolation_result.value_if())});
            continue;
        }

        const char c = input[offset++];
        if (c == '"')
        {
            return Result<std::string>::success(value);
        }

        if (static_cast<unsigned char>(c) < 32)
        {
            return Result<std::string>::failure(
                fail("control character in string", explicit_values() ? start : SourceLocation{offset + 1}));
        }

        if (c == '\\')
        {
            auto read_escape_result = read_escape(value, start);
            if (auto *error = read_escape_result.error_if())
            {
                return Result<std::string>::failure(std::move(*error));
            }

            continue;
        }

        value += c;
    }

    return Result<std::string>::failure(fail("unterminated string"));
}

Result<void> Lexer::read_escape(std::string &value, SourceLocation start)
{
    if (explicit_values() && input.substr(offset).starts_with(interpolation_opener))
    {
        value += interpolation_opener;
        offset += interpolation_opener.size();
        return Result<void>::success();
    }

    if (offset == input.size() || (input[offset] != '\\' && input[offset] != '"' && input[offset] != '/'))
    {
        return Result<void>::failure(
            fail("unsupported string escape",
                 explicit_values() && offset < input.size() ? start : SourceLocation{offset + 1}));
    }

    value += input[offset++];

    return Result<void>::success();
}

Result<Located<bool>> Lexer::boolean_value()
{
    const auto start = location();
    if (explicit_values())
    {
        auto value_kind_result = value_kind();
        if (auto *error = value_kind_result.error_if())
        {
            return Result<Located<bool>>::failure(std::move(*error));
        }

        const auto kind = std::move(*value_kind_result.value_if());
        if (kind != SourceToken::Boolean)
        {
            return Result<Located<bool>>::failure(wrong_type("a boolean"));
        }
    }

    const bool enabled = remaining().starts_with("true");
    if (!enabled && !remaining().starts_with("false"))
    {
        return Result<Located<bool>>::failure(fail("expected a boolean", start));
    }

    auto expect_result = expect(enabled ? "true" : "false");
    if (auto *error = expect_result.error_if())
    {
        return Result<Located<bool>>::failure(std::move(*error));
    }

    return Result<Located<bool>>::success(Located<bool>{enabled, span(start, SourceToken::Boolean)});
}
} // namespace dh::syntax
