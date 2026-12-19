#include <darkhephy/models/utf8.hpp>
#include <darkhephy/syntax/lexer.hpp>
#include <stdexcept>

namespace dh::syntax
{
namespace
{
constexpr std::string_view format_two_version = "2";
constexpr std::string_view utf8_bom = "\xef\xbb\xbf";
} // namespace

Lexer::Lexer(std::string_view text, bool comments, std::string_view file)
    : offset(text.starts_with(utf8_bom) ? utf8_bom.size() : 0), source_file(file), storage(text),
      input(storage), allow_comments(comments)
{
}

std::string variable_diagnostic(const VariableSource &source, std::string_view message)
{
    const auto diagnostic = at_source(source.span, message);
    return source.file.empty() ? diagnostic : source.file + ": " + diagnostic;
}

bool Lexer::explicit_values() const
{
    return edition == DefinitionEdition::Format2;
}

DefinitionEdition Lexer::read_edition()
{
    const auto start = offset;
    const auto number = [&] {
        expect("format");
        const auto version = bare_token();
        if (version != definition_format_version && version != format_two_version)
        {
            fail("expected format 1 or format 2");
        }

        offset += version.size();
        return version;
    };

    if (number() == format_two_version)
    {
        edition = DefinitionEdition::Format2;
        offset = start;
        number();
        if (const auto invalid = invalid_utf8(input))
        {
            fail("invalid UTF-8", {*invalid + 1});
        }
    }

    return edition;
}

SourceLocation Lexer::location()
{
    remaining();
    return {offset + 1};
}

SourceLocation Lexer::span(SourceLocation start, SourceToken kind) const
{
    return explicit_values() ? SourceLocation{start.byte, offset + 1 - start.byte, kind} : start;
}

[[noreturn]] void Lexer::variable_error(std::string_view message, SourceLocation source) const
{
    throw std::invalid_argument(variable_diagnostic({source, std::string(source_file)}, message));
}

[[noreturn]] void Lexer::fail(const std::string &message, SourceLocation source) const
{
    if (module_file || diagnose_variable_source)
    {
        variable_error(message, source);
    }

    throw std::invalid_argument(at_source(source, message));
}

[[noreturn]] void Lexer::fail(const std::string &message) const
{
    fail(message, {offset + 1});
}

} // namespace dh::syntax
