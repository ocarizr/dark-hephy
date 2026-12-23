#pragma once
#include <algorithm>
#include <functional>
#include <syntax/lexer.hpp>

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
    std::function<Result<void>(ModuleDeclaration, const Located<std::string> &)> prefix{};
    std::function<Result<void>(const ModuleMember &)> member{};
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

    Result<Located<Initializer>> read_initializer();
    Result<std::optional<DeclarationHead>> next_entry_declaration();

  protected:
    Result<void> begin_module();
    Result<std::optional<ModuleDeclaration>> next_module_declaration();
    Result<Located<Initializer>> variable_initializer();
    Result<Located<std::string>> import_alias();

  private:
    Result<ModuleMember> read_module_member(ModuleDeclaration declaration, const ModuleObserver &observe);
    friend Result<Module> parse_module(std::string_view text, std::string_view file,
                                       const ModuleObserver &observe);
};

Result<Module> parse_module(std::string_view text, std::string_view file = {},
                            const ModuleObserver &observe = {});
} // namespace dh::syntax
