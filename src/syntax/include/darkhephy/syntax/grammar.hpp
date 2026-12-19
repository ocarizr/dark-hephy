#pragma once
#include <algorithm>
#include <darkhephy/syntax/lexer.hpp>
#include <functional>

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

struct ModuleObserver
{
    std::function<void(ModuleDeclaration, const Located<std::string> &)> prefix{};
    std::function<void(const ModuleMember &)> member{};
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
    friend Module parse_module(std::string_view text, std::string_view file, const ModuleObserver &observe);
};

Module parse_module(std::string_view text, std::string_view file = {}, const ModuleObserver &observe = {});
} // namespace dh::syntax
