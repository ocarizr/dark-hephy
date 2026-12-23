#include <syntax/grammar.hpp>
#include <utility>

namespace dh::syntax
{
namespace
{
struct EntryKeyword
{
    std::string_view spelling;
    EntryDeclaration kind;
    bool format_two = false;
};

constexpr EntryKeyword entry_keywords[]{
    {"engine", EntryDeclaration::Engine},
    {"store", EntryDeclaration::Store},
    {"content_policy", EntryDeclaration::ContentPolicy, true},
    {"secret_store", EntryDeclaration::SecretStore, true},
    {"secret", EntryDeclaration::SecretInput, true},
    {"environment", EntryDeclaration::Environment},
    {"pipeline", EntryDeclaration::Pipeline},
    {variable_keyword, EntryDeclaration::Variable, true},
    {"parameter", EntryDeclaration::Parameter, true},
    {import_keyword, EntryDeclaration::Import, true},
    {export_keyword, EntryDeclaration::Export, true},
};
} // namespace

Result<std::optional<DeclarationHead>> Grammar::next_entry_declaration()
{
    if (remaining().empty())
    {
        return Result<std::optional<DeclarationHead>>::success(std::optional<DeclarationHead>{std::nullopt});
    }

    const auto start = location();
    auto word_result = word();
    if (auto *error = word_result.error_if())
    {
        return Result<std::optional<DeclarationHead>>::failure(std::move(*error));
    }

    auto spelling = std::move(*word_result.value_if());
    const auto keyword = std::ranges::find(entry_keywords, spelling, &EntryKeyword::spelling);
    const auto enabled = keyword != std::end(entry_keywords) && (!keyword->format_two || explicit_values());
    return Result<std::optional<DeclarationHead>>::success(std::optional<DeclarationHead>{
        DeclarationHead{enabled ? keyword->kind : EntryDeclaration::Unknown, std::move(spelling),
                        span(start, SourceToken::Identifier)}});
}

Result<Located<Initializer>> Grammar::read_initializer()
{
    const auto start = location();
    const auto token = bare_token();
    auto value_kind_result = value_kind(false);
    if (auto *error = value_kind_result.error_if())
    {
        return Result<Located<Initializer>>::failure(std::move(*error));
    }

    const auto kind = std::move(*value_kind_result.value_if());
    switch (kind)
    {
    case SourceToken::VariableReference: {
        auto variable_reference_result = variable_reference();
        if (auto *error = variable_reference_result.error_if())
        {
            return Result<Located<Initializer>>::failure(std::move(*error));
        }

        auto reference = std::move(*variable_reference_result.value_if());
        const auto source = reference.source.span;
        return Result<Located<Initializer>>::success(Located<Initializer>{std::move(reference), source});
    }
    case SourceToken::String: {
        StringTemplate value;
        auto quoted_result = quoted(&value.interpolations);
        if (auto *error = quoted_result.error_if())
        {
            return Result<Located<Initializer>>::failure(std::move(*error));
        }

        value.literal = std::move(*quoted_result.value_if());
        if (!value.interpolations.empty())
        {
            return Result<Located<Initializer>>::success(
                Located<Initializer>{std::move(value), span(start, SourceToken::StringTemplate)});
        }

        return Result<Located<Initializer>>::success(
            Located<Initializer>{ScalarLiteral{std::move(value.literal)}, span(start, SourceToken::String)});
    }
    case SourceToken::Boolean:
        offset += token.size();
        return Result<Located<Initializer>>::success(
            Located<Initializer>{ScalarLiteral{token == "true"}, span(start, SourceToken::Boolean)});
    case SourceToken::Integer: {
        auto integer_literal_result = integer_literal(token);
        if (auto *error = integer_literal_result.error_if())
        {
            return Result<Located<Initializer>>::failure(std::move(*error));
        }

        const auto integer = std::move(*integer_literal_result.value_if());
        offset += token.size();
        return Result<Located<Initializer>>::success(
            Located<Initializer>{ScalarLiteral{integer}, span(start, SourceToken::Integer)});
    }
    case SourceToken::Identifier: {
        auto identifier_value_result = identifier_value("an enum member");
        if (auto *error = identifier_value_result.error_if())
        {
            return Result<Located<Initializer>>::failure(std::move(*error));
        }

        auto literal = std::move(*identifier_value_result.value_if());
        return Result<Located<Initializer>>::success(
            Located<Initializer>{BareInitializer{std::move(literal.value)}, literal.source});
    }
    case SourceToken::Reference: {
        auto reference_value_result = reference_value("a resource reference");
        if (auto *error = reference_value_result.error_if())
        {
            return Result<Located<Initializer>>::failure(std::move(*error));
        }

        auto reference = std::move(*reference_value_result.value_if());
        const auto source = reference.source;
        return Result<Located<Initializer>>::success(Located<Initializer>{std::move(reference), source});
    }
    default: {
        return Result<Located<Initializer>>::failure(wrong_type("a scalar literal or variable reference"));
    }
    }
}

Result<void> Grammar::begin_module()
{
    module_file = true;
    auto read_edition_result = read_edition();
    if (auto *error = read_edition_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (std::move(*read_edition_result.value_if()) != DefinitionEdition::Format2)
    {
        return Result<void>::failure(fail("expected format 2 module", {offset}));
    }

    return Result<void>::success();
}

Result<std::optional<ModuleDeclaration>> Grammar::next_module_declaration()
{
    if (remaining().empty())
    {
        return Result<std::optional<ModuleDeclaration>>::success(
            std::optional<ModuleDeclaration>{std::nullopt});
    }

    const auto start = location();
    auto word_result = word();
    if (auto *error = word_result.error_if())
    {
        return Result<std::optional<ModuleDeclaration>>::failure(std::move(*error));
    }

    const auto declaration = std::move(*word_result.value_if());
    if (declaration == import_keyword)
    {
        return Result<std::optional<ModuleDeclaration>>::success(
            std::optional<ModuleDeclaration>{ModuleDeclaration::Import});
    }

    if (declaration == variable_keyword)
    {
        return Result<std::optional<ModuleDeclaration>>::success(
            std::optional<ModuleDeclaration>{ModuleDeclaration::Variable});
    }

    if (declaration == export_keyword)
    {
        auto expect_result = expect(variable_keyword);
        if (auto *error = expect_result.error_if())
        {
            return Result<std::optional<ModuleDeclaration>>::failure(std::move(*error));
        }

        return Result<std::optional<ModuleDeclaration>>::success(
            std::optional<ModuleDeclaration>{ModuleDeclaration::Export});
    }

    return Result<std::optional<ModuleDeclaration>>::failure(
        fail("expected a module declaration (import, let or export let)", start));
}

Result<Located<Initializer>> Grammar::variable_initializer()
{
    auto expect_result = expect("=");
    if (auto *error = expect_result.error_if())
    {
        return Result<Located<Initializer>>::failure(std::move(*error));
    }

    return read_initializer();
}

Result<Located<std::string>> Grammar::import_alias()
{
    auto expect_result = expect("as");
    if (auto *error = expect_result.error_if())
    {
        return Result<Located<std::string>>::failure(std::move(*error));
    }

    return identifier_value("a module alias");
}

Result<ModuleMember> Grammar::read_module_member(ModuleDeclaration declaration, const ModuleObserver &observe)
{
    const bool import = declaration == ModuleDeclaration::Import;
    auto read_name = import ? string_value() : identifier_value("a variable name");
    if (auto *error = read_name.error_if())
    {
        return Result<ModuleMember>::failure(std::move(*error));
    }

    auto &name = *read_name.value_if();
    if (observe.prefix)
    {
        auto prefix = observe.prefix(declaration, name);
        if (auto *error = prefix.error_if())
        {
            return Result<ModuleMember>::failure(std::move(*error));
        }
    }

    if (import)
    {
        auto alias = import_alias();
        if (auto *error = alias.error_if())
        {
            return Result<ModuleMember>::failure(std::move(*error));
        }

        return Result<ModuleMember>::success(
            ImportDeclaration{std::move(name), std::move(*alias.value_if())});
    }

    auto initializer = variable_initializer();
    if (auto *error = initializer.error_if())
    {
        return Result<ModuleMember>::failure(std::move(*error));
    }

    return Result<ModuleMember>::success(VariableDeclaration{
        std::move(name), std::move(*initializer.value_if()), declaration == ModuleDeclaration::Export});
}

Result<Module> parse_module(std::string_view text, std::string_view file, const ModuleObserver &observe)
{
    Grammar grammar(text, true, file);
    auto begin_module_result = grammar.begin_module();
    if (auto *error = begin_module_result.error_if())
    {
        return Result<Module>::failure(std::move(*error));
    }

    Module module;
    while (true)
    {
        auto next_module_declaration_result = grammar.next_module_declaration();
        if (auto *error = next_module_declaration_result.error_if())
        {
            return Result<Module>::failure(std::move(*error));
        }

        const auto declaration = std::move(*next_module_declaration_result.value_if());
        if (!declaration)
        {
            break;
        }

        auto member = grammar.read_module_member(*declaration, observe);
        if (auto *error = member.error_if())
        {
            return Result<Module>::failure(std::move(*error));
        }

        module.push_back(std::move(*member.value_if()));
        if (observe.member)
        {
            auto member_result = observe.member(module.back());
            if (auto *error = member_result.error_if())
            {
                return Result<Module>::failure(std::move(*error));
            }
        }
    }

    return Result<Module>::success(std::move(module));
}
} // namespace dh::syntax
