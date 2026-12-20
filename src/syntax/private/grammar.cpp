#include <darkhephy/syntax/grammar.hpp>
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

std::optional<DeclarationHead> Grammar::next_entry_declaration()
{
    if (remaining().empty())
    {
        return std::nullopt;
    }

    const auto start = location();
    auto spelling = word();
    const auto keyword = std::ranges::find(entry_keywords, spelling, &EntryKeyword::spelling);
    const auto enabled = keyword != std::end(entry_keywords) && (!keyword->format_two || explicit_values());
    return DeclarationHead{enabled ? keyword->kind : EntryDeclaration::Unknown, std::move(spelling),
                           span(start, SourceToken::Identifier)};
}

Located<Initializer> Grammar::read_initializer()
{
    const auto start = location();
    const auto token = bare_token();
    switch (value_kind(false))
    {
    case SourceToken::VariableReference: {
        auto reference = variable_reference();
        const auto source = reference.source.span;
        return {std::move(reference), source};
    }
    case SourceToken::String: {
        StringTemplate value;
        value.literal = quoted(&value.interpolations);
        if (!value.interpolations.empty())
        {
            return {std::move(value), span(start, SourceToken::StringTemplate)};
        }

        return {ScalarLiteral{std::move(value.literal)}, span(start, SourceToken::String)};
    }
    case SourceToken::Boolean:
        offset += token.size();
        return {ScalarLiteral{token == "true"}, span(start, SourceToken::Boolean)};
    case SourceToken::Integer: {
        const auto integer = integer_literal(token);
        offset += token.size();
        return {ScalarLiteral{integer}, span(start, SourceToken::Integer)};
    }
    case SourceToken::Identifier: {
        auto literal = identifier_value("an enum member");
        return {BareInitializer{std::move(literal.value)}, literal.source};
    }
    case SourceToken::Reference: {
        auto reference = reference_value("a resource reference");
        const auto source = reference.source;
        return {std::move(reference), source};
    }
    default:
        wrong_type("a scalar literal or variable reference");
    }
}

void Grammar::begin_module()
{
    module_file = true;
    if (read_edition() != DefinitionEdition::Format2)
    {
        fail("expected format 2 module", {offset});
    }
}

std::optional<ModuleDeclaration> Grammar::next_module_declaration()
{
    if (remaining().empty())
    {
        return std::nullopt;
    }

    const auto start = location();
    const auto declaration = word();
    if (declaration == import_keyword)
    {
        return ModuleDeclaration::Import;
    }

    if (declaration == variable_keyword)
    {
        return ModuleDeclaration::Variable;
    }

    if (declaration == export_keyword)
    {
        expect(variable_keyword);
        return ModuleDeclaration::Export;
    }

    fail("expected a module declaration (import, let or export let)", start);
}

Located<Initializer> Grammar::variable_initializer()
{
    expect("=");
    return read_initializer();
}

Located<std::string> Grammar::import_alias()
{
    expect("as");
    return identifier_value("a module alias");
}

Module parse_module(std::string_view text, std::string_view file, const ModuleObserver &observe)
{
    Grammar grammar(text, true, file);
    grammar.begin_module();
    Module module;
    while (const auto declaration = grammar.next_module_declaration())
    {
        if (*declaration == ModuleDeclaration::Import)
        {
            auto path = grammar.string_value();
            if (observe.prefix)
            {
                observe.prefix(*declaration, path);
            }

            module.emplace_back(ImportDeclaration{std::move(path), grammar.import_alias()});
        }
        else
        {
            auto name = grammar.identifier_value("a variable name");
            if (observe.prefix)
            {
                observe.prefix(*declaration, name);
            }

            module.emplace_back(VariableDeclaration{std::move(name), grammar.variable_initializer(),
                                                    *declaration == ModuleDeclaration::Export});
        }

        if (observe.member)
        {
            observe.member(module.back());
        }
    }

    return module;
}
} // namespace dh::syntax
