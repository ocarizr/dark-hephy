#include "entry_parser.hpp"
#include <stdexcept>

namespace dh::syntax
{
namespace
{
using Kind = EntryKind;
using Form = EntryValue;

Kind entry_kind(EntryDeclaration kind)
{
    switch (kind)
    {
    case EntryDeclaration::Engine:
        return Kind::Engine;
    case EntryDeclaration::Store:
        return Kind::Store;
    case EntryDeclaration::ContentPolicy:
        return Kind::ContentPolicy;
    case EntryDeclaration::SecretStore:
        return Kind::SecretStore;
    case EntryDeclaration::SecretInput:
        return Kind::SecretInput;
    case EntryDeclaration::Environment:
        return Kind::Environment;
    case EntryDeclaration::Pipeline:
        return Kind::Pipeline;
    case EntryDeclaration::Variable:
        return Kind::Variable;
    case EntryDeclaration::Parameter:
        return Kind::Parameter;
    case EntryDeclaration::Import:
        return Kind::Import;
    default:
        throw std::logic_error("Expected a definition declaration");
    }
}

constexpr EntryField parameter_fields[]{
    {Kind::Type, "type", Form::Identifier, "a parameter type"},
    {Kind::Default, "default", Form::Initializer},
    {Kind::Source, "source", Form::Literal},
};
} // namespace

EntryParser::EntryParser(std::string_view text, std::string_view file, const EntryObserver &observer)
    : Grammar(text, true, file), observe(observer)
{
}

void EntryParser::notify(EntryStage stage, const EntryNode *node, const EntryNode *parent)
{
    if (observe)
    {
        observe({stage, edition, node, parent, root, {offset + 1}, diagnose_variable_source});
    }
}

Entry EntryParser::parse()
{
    Entry result{read_edition(), {}};
    notify(EntryStage::Edition);
    while (const auto head = next_entry_declaration())
    {
        if (head->kind == EntryDeclaration::Export)
        {
            variable_error("export is only allowed in a module declaration", {head->source.byte});
        }

        if (head->kind == EntryDeclaration::Unknown)
        {
            fail("unknown or duplicate declaration: " + head->spelling,
                 explicit_values() ? SourceLocation{head->source.byte} : SourceLocation{offset + 1});
        }

        auto &node = result.declarations.emplace_back(EntryNode{entry_kind(head->kind), head->source});
        root = &node;
        notify(EntryStage::Keyword, &node);
        declaration(node);
    }

    root = nullptr;
    notify(EntryStage::End);
    return result;
}

void EntryParser::declaration(EntryNode &node)
{
    if (node.kind == Kind::Variable)
    {
        variable(node, nullptr);
        return;
    }

    if (node.kind == Kind::Parameter)
    {
        parameter(node);
        return;
    }

    if (node.kind == Kind::Import)
    {
        import(node);
        return;
    }

    switch (node.kind)
    {
    case Kind::Engine:
        declaration_name(node, "a bare engine provider ID");
        engine(node);
        break;
    case Kind::ContentPolicy:
        declaration_name(node, "a content_policy name");
        content_policy(node);
        break;
    case Kind::SecretStore:
        declaration_name(node, "a secret store alias");
        secret(node, "provider", true);
        break;
    case Kind::SecretInput:
        declaration_name(node, "a secret input alias");
        secret(node, "store", false);
        break;
    case Kind::Store:
        declaration_name(node);
        store(node);
        break;
    case Kind::Environment:
        declaration_name(node);
        environment(node);
        break;
    case Kind::Pipeline:
        declaration_name(node);
        pipeline(node);
        break;
    default:
        throw std::logic_error("Expected a definition declaration");
    }
}

void EntryParser::declaration_name(EntryNode &node, std::string_view expected)
{
    if (explicit_values() && !expected.empty())
    {
        node.name = identifier_value(expected);
    }
    else
    {
        const auto start = location();
        auto name = word();
        node.name = Located<std::string>{std::move(name), span(start, SourceToken::Identifier)};
    }

    notify(EntryStage::Open, &node);
}

const EntryField &EntryParser::field(std::span<const EntryField> catalog, std::set<Kind> &seen,
                                     bool assignment)
{
    const auto start = location();
    const auto name = word();
    const auto match = std::ranges::find(catalog, name, &EntryField::spelling);
    if (match == catalog.end())
    {
        fail("unknown field: " + name, start);
    }

    if (!seen.insert(match->kind).second)
    {
        fail("duplicate field: " + name, start);
    }

    if (assignment)
    {
        expect("=");
    }

    return *match;
}

EntryNode &EntryParser::append(EntryNode &parent, Kind kind, SourceLocation source)
{
    return parent.children.emplace_back(EntryNode{kind, source});
}

void EntryParser::value(EntryNode &node, Form form, std::string_view expected, const EntryNode &parent)
{
    node.value = parse_value(form, expected);
    notify(EntryStage::Value, &node, &parent);
}

void EntryParser::close(EntryNode &node, const EntryNode *parent)
{
    notify(EntryStage::Close, &node, parent);
    expect("}");
    node.extent = span(node.source, SourceToken::Object);
}

void EntryParser::variable(EntryNode &node, const EntryNode *parent)
{
    diagnose_variable_source = true;
    node.name = identifier_value("a variable name");
    notify(EntryStage::Open, &node, parent);
    node.value = variable_initializer();
    notify(EntryStage::Value, &node, parent);
    diagnose_variable_source = false;
}

void EntryParser::parameter(EntryNode &node)
{
    diagnose_variable_source = true;
    declaration_name(node, "a parameter name");
    expect("{");
    std::set<Kind> seen;
    while (!remaining().starts_with('}'))
    {
        const auto start = location();
        const auto &spec = field(parameter_fields, seen);
        auto &child = append(node, spec.kind, start);
        if (spec.kind == Kind::Source)
        {
            environment_source(child, node);
        }
        else
        {
            value(child, spec.form, spec.expected, node);
        }
    }

    if (!seen.contains(Kind::Type))
    {
        fail("missing required field: type");
    }

    close(node);
    diagnose_variable_source = false;
}

void EntryParser::environment_source(EntryNode &node, const EntryNode &parent)
{
    constexpr std::string_view env = "env";
    const auto function = identifier_value(env);
    if (function.value != env)
    {
        fail("expected env here", function.source);
    }

    expect("(");
    value(node, Form::Literal, {}, parent);
    expect(")");
}

void EntryParser::import(EntryNode &node)
{
    diagnose_variable_source = true;
    auto path = string_value();
    node.value = Located<Initializer>{ScalarLiteral{std::move(path.value)}, path.source};
    notify(EntryStage::Value, &node);
    node.name = import_alias();
    notify(EntryStage::Open, &node);
    diagnose_variable_source = false;
}

Entry parse_entry(std::string_view text, std::string_view file, const EntryObserver &observe)
{
    return EntryParser(text, file, observe).parse();
}
} // namespace dh::syntax
