#pragma once
#include <cstdint>
#include <darkhephy/syntax/ast.hpp>
#include <optional>

namespace dh::syntax
{
bool valid_identifier(std::string_view token);
std::optional<std::int64_t> parse_integer(std::string_view token);
std::string variable_diagnostic(const VariableSource &source, std::string_view message);

class Lexer
{
  public:
    explicit Lexer(std::string_view text, bool comments = true, std::string_view file = {});
    Lexer(const Lexer &) = delete;
    Lexer &operator=(const Lexer &) = delete;

    bool explicit_values() const;
    DefinitionEdition read_edition();
    SourceLocation location();
    SourceLocation span(SourceLocation start, SourceToken kind) const;
    VariableReference variable_reference();
    SourceToken value_kind(bool validate_integer = true);
    [[noreturn]] void wrong_type(std::string_view expected);
    Located<std::string> identifier_value(std::string_view expected);
    Located<std::string> string_value();
    Located<bool> boolean_value();
    Located<std::string> reference_value(std::string_view expected);
    std::string_view remaining();
    std::string word();
    void expect(std::string_view token);
    void expect_value_delimiter(std::string_view delimiter, std::string_view expected);
    std::string quoted(std::vector<Interpolation> *interpolations = nullptr);

  protected:
    [[noreturn]] void fail(const std::string &message, SourceLocation source) const;
    [[noreturn]] void fail(const std::string &message) const;
    [[noreturn]] void variable_error(std::string_view message, SourceLocation source) const;
    std::string_view bare_token();
    std::int64_t integer_literal(std::string_view token);

    std::size_t offset;
    std::string source_file;
    bool diagnose_variable_source = false;
    bool module_file = false;
    DefinitionEdition edition = DefinitionEdition::Format1;

  private:
    const std::string storage;
    const std::string_view input;
    const bool allow_comments;

    VariableReference named_reference(std::string_view token, SourceLocation source, std::string_view error);
    VariableReference interpolation();
    SourceToken bare_kind(bool validate_integer);
    void read_escape(std::string &value, SourceLocation start);
};
} // namespace dh::syntax
