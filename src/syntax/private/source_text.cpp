#include <models/utf8.hpp>
#include <syntax/lexer.hpp>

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

Result<DefinitionEdition> Lexer::read_edition()
{
    const auto start = offset;
    const auto number = [&]() -> Result<std::string_view> {
        auto expect_result = expect("format");
        if (auto *error = expect_result.error_if())
        {
            return Result<std::string_view>::failure(std::move(*error));
        }

        const auto version = bare_token();
        if (version != definition_format_version && version != format_two_version)
        {
            return Result<std::string_view>::failure(fail("expected format 1 or format 2"));
        }

        offset += version.size();
        return Result<std::string_view>::success(version);
    };

    auto number_2_result = number();
    if (auto *error = number_2_result.error_if())
    {
        return Result<DefinitionEdition>::failure(std::move(*error));
    }

    const auto version = std::move(*number_2_result.value_if());
    if (version == format_two_version)
    {
        edition = DefinitionEdition::Format2;
        offset = start;
        auto number_result = number();
        if (auto *error = number_result.error_if())
        {
            return Result<DefinitionEdition>::failure(std::move(*error));
        }

        if (const auto invalid = invalid_utf8(input))
        {
            return Result<DefinitionEdition>::failure(fail("invalid UTF-8", {*invalid + 1}));
        }
    }

    return Result<DefinitionEdition>::success(edition);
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

Error Lexer::variable_error(std::string_view message, SourceLocation source) const
{
    return {ErrorCode::InvalidInput, variable_diagnostic({source, source_file}, message)};
}

Error Lexer::fail(const std::string &message, SourceLocation source) const
{
    if (module_file || diagnose_variable_source)
    {
        return variable_error(message, source);
    }

    return {ErrorCode::InvalidInput, at_source(source, message)};
}

Error Lexer::fail(const std::string &message) const
{
    return fail(message, {offset + 1});
}

} // namespace dh::syntax
