#pragma once
#include <algorithm>
#include <darkhephy/syntax/lexer.hpp>
#include <set>

namespace dh::syntax
{
inline constexpr std::string_view variable_keyword = "let";
inline constexpr std::string_view import_keyword = "import";
inline constexpr std::string_view export_keyword = "export";

enum class ModuleDeclaration
{
    Import,
    Variable,
    Export,
};

template <typename Field> struct FieldSpec
{
    Field field;
    std::string_view spelling;
};

enum class EntryDeclaration
{
    Engine,
    Store,
    ContentPolicy,
    SecretStore,
    SecretInput,
    Environment,
    Pipeline,
    Variable,
    Parameter,
    Import,
    Export,
    Unknown,
};

struct DeclarationHead
{
    EntryDeclaration kind;
    std::string spelling;
    SourceLocation source;
};

class Grammar : public Lexer
{
  public:
    using Lexer::Lexer;

    Located<Initializer> read_initializer();
    std::optional<DeclarationHead> next_entry_declaration();

    template <typename Field, size_t N>
    Field read_field(const FieldSpec<Field> (&catalog)[N], std::set<Field> &seen,
                     bool expect_assignment = true)
    {
        const auto start = location();
        const auto name = word();
        const auto match = std::ranges::find(catalog, name, &FieldSpec<Field>::spelling);
        if (match == std::end(catalog))
        {
            fail("unknown field: " + name, start);
        }

        if (!seen.insert(match->field).second)
        {
            fail("duplicate field: " + name, start);
        }

        if (expect_assignment)
        {
            expect("=");
        }

        return match->field;
    }

    template <typename ReadElement> auto array_elements(ReadElement read)
    {
        std::vector<decltype(read())> elements;
        if (!remaining().starts_with(']'))
        {
            elements.push_back(read());
            while (remaining().starts_with(','))
            {
                expect(",");
                elements.push_back(read());
            }
        }

        expect("]");
        return elements;
    }

  protected:
    void begin_module();
    std::optional<ModuleDeclaration> next_module_declaration();
    Located<Initializer> variable_initializer();
    Located<std::string> import_alias();

  private:
    friend Module parse_module(std::string_view text, std::string_view file);
};

Module parse_module(std::string_view text, std::string_view file = {});
} // namespace dh::syntax
