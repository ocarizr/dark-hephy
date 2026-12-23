#pragma once
#include <cstdint>
#include <optional>
#include <result/result.hpp>
#include <syntax/ast.hpp>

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
    Result<DefinitionEdition> read_edition();
    SourceLocation location();
    SourceLocation span(SourceLocation start, SourceToken kind) const;
    Result<VariableReference> variable_reference();
    Result<SourceToken> value_kind(bool validate_integer = true);
    Error wrong_type(std::string_view expected);
    Result<Located<std::string>> identifier_value(std::string_view expected);
    Result<Located<std::string>> string_value();
    Result<Located<bool>> boolean_value();
    Result<Located<std::string>> reference_value(std::string_view expected);
    std::string_view remaining();
    Result<std::string> word();
    Result<void> expect(std::string_view token);
    Result<void> expect_value_delimiter(std::string_view delimiter, std::string_view expected);
    Result<std::string> quoted(std::vector<Interpolation> *interpolations = nullptr);

  protected:
    Error fail(const std::string &message, SourceLocation source) const;
    Error fail(const std::string &message) const;
    Error variable_error(std::string_view message, SourceLocation source) const;
    std::string_view bare_token();
    Result<std::int64_t> integer_literal(std::string_view token);

    std::size_t offset;
    std::string source_file;
    bool diagnose_variable_source = false;
    bool module_file = false;
    DefinitionEdition edition = DefinitionEdition::Format1;

  private:
    const std::string storage;
    const std::string_view input;
    const bool allow_comments;

    Result<VariableReference> named_reference(std::string_view token, SourceLocation source,
                                              std::string_view error);
    Result<VariableReference> interpolation();
    Result<SourceToken> bare_kind(bool validate_integer);
    Result<void> read_escape(std::string &value, SourceLocation start);
};
} // namespace dh::syntax
