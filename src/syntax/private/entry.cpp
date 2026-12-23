#include "entry_parser.hpp"

namespace dh::syntax
{
namespace
{
using Kind = EntryKind;
using Form = EntryValue;

Result<Kind> entry_kind(EntryDeclaration kind)
{
    switch (kind)
    {
    case EntryDeclaration::Engine:
        return Result<Kind>::success(Kind::Engine);
    case EntryDeclaration::Store:
        return Result<Kind>::success(Kind::Store);
    case EntryDeclaration::ContentPolicy:
        return Result<Kind>::success(Kind::ContentPolicy);
    case EntryDeclaration::SecretStore:
        return Result<Kind>::success(Kind::SecretStore);
    case EntryDeclaration::SecretInput:
        return Result<Kind>::success(Kind::SecretInput);
    case EntryDeclaration::Environment:
        return Result<Kind>::success(Kind::Environment);
    case EntryDeclaration::Pipeline:
        return Result<Kind>::success(Kind::Pipeline);
    case EntryDeclaration::Variable:
        return Result<Kind>::success(Kind::Variable);
    case EntryDeclaration::Parameter:
        return Result<Kind>::success(Kind::Parameter);
    case EntryDeclaration::Import:
        return Result<Kind>::success(Kind::Import);
    default:
        return Result<Kind>::failure({ErrorCode::InvalidState, "Expected a definition declaration"});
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

Result<void> EntryParser::notify(EntryStage stage, const EntryNode *node, const EntryNode *parent)
{
    if (observe)
    {
        auto observe_result =
            observe({stage, edition, node, parent, root, {offset + 1}, diagnose_variable_source});
        if (auto *error = observe_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    return Result<void>::success();
}

Result<Entry> EntryParser::parse()
{
    auto read_edition_result = read_edition();
    if (auto *error = read_edition_result.error_if())
    {
        return Result<Entry>::failure(std::move(*error));
    }

    Entry result{std::move(*read_edition_result.value_if()), {}};
    auto notify_3_result = notify(EntryStage::Edition);
    if (auto *error = notify_3_result.error_if())
    {
        return Result<Entry>::failure(std::move(*error));
    }

    while (true)
    {
        auto next_entry_declaration_result = next_entry_declaration();
        if (auto *error = next_entry_declaration_result.error_if())
        {
            return Result<Entry>::failure(std::move(*error));
        }

        const auto head = std::move(*next_entry_declaration_result.value_if());
        if (!head)
        {
            break;
        }

        if (head->kind == EntryDeclaration::Export)
        {
            return Result<Entry>::failure(
                variable_error("export is only allowed in a module declaration", {head->source.byte}));
        }

        if (head->kind == EntryDeclaration::Unknown)
        {
            return Result<Entry>::failure(
                fail("unknown or duplicate declaration: " + head->spelling,
                     explicit_values() ? SourceLocation{head->source.byte} : SourceLocation{offset + 1}));
        }

        auto entry_kind_result = entry_kind(head->kind);
        if (auto *error = entry_kind_result.error_if())
        {
            return Result<Entry>::failure(std::move(*error));
        }

        const auto kind = std::move(*entry_kind_result.value_if());
        auto &node = result.declarations.emplace_back(EntryNode{kind, head->source});
        root = &node;
        auto notify_2_result = notify(EntryStage::Keyword, &node);
        if (auto *error = notify_2_result.error_if())
        {
            return Result<Entry>::failure(std::move(*error));
        }

        auto declaration_result = declaration(node);
        if (auto *error = declaration_result.error_if())
        {
            return Result<Entry>::failure(std::move(*error));
        }
    }

    root = nullptr;
    auto notify_result = notify(EntryStage::End);
    if (auto *error = notify_result.error_if())
    {
        return Result<Entry>::failure(std::move(*error));
    }

    return Result<Entry>::success(std::move(result));
}

Result<void> EntryParser::declaration(EntryNode &node)
{
    if (node.kind == Kind::Variable)
    {
        return variable(node, nullptr);
    }

    if (node.kind == Kind::Parameter)
    {
        return parameter(node);
    }

    if (node.kind == Kind::Import)
    {
        return import(node);
    }

    constexpr std::pair<Kind, std::string_view> names[]{
        {Kind::Engine, "a bare engine provider ID"},
        {Kind::ContentPolicy, "a content_policy name"},
        {Kind::SecretStore, "a secret store alias"},
        {Kind::SecretInput, "a secret input alias"},
    };
    const auto name = std::ranges::find(names, node.kind, &std::pair<Kind, std::string_view>::first);
    auto declared = declaration_name(node, name == std::end(names) ? std::string_view{} : name->second);
    if (!declared)
    {
        return declared;
    }

    switch (node.kind)
    {
    case Kind::Engine:
        return engine(node);
    case Kind::ContentPolicy:
        return content_policy(node);
    case Kind::SecretStore:
        return secret(node, "provider", true);
    case Kind::SecretInput:
        return secret(node, "store", false);
    case Kind::Store:
        return store(node);
    case Kind::Environment:
        return environment(node);
    case Kind::Pipeline:
        return pipeline(node);
    default:
        return Result<void>::failure({ErrorCode::InvalidState, "Expected a definition declaration"});
    }
}

Result<void> EntryParser::declaration_name(EntryNode &node, std::string_view expected)
{
    if (explicit_values() && !expected.empty())
    {
        auto identifier_value_result = identifier_value(expected);
        if (auto *error = identifier_value_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        node.name = std::move(*identifier_value_result.value_if());
    }
    else
    {
        const auto start = location();
        auto word_result = word();
        if (auto *error = word_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto name = std::move(*word_result.value_if());
        node.name = Located<std::string>{std::move(name), span(start, SourceToken::Identifier)};
    }

    auto notify_result = notify(EntryStage::Open, &node);
    if (auto *error = notify_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::success();
}

Result<const EntryField *> EntryParser::field(std::span<const EntryField> catalog, std::set<Kind> &seen,
                                              bool assignment)
{
    const auto start = location();
    auto word_result = word();
    if (auto *error = word_result.error_if())
    {
        return Result<const EntryField *>::failure(std::move(*error));
    }

    const auto name = std::move(*word_result.value_if());
    const auto match = std::ranges::find(catalog, name, &EntryField::spelling);
    if (match == catalog.end())
    {
        return Result<const EntryField *>::failure(fail("unknown field: " + name, start));
    }

    if (!seen.insert(match->kind).second)
    {
        return Result<const EntryField *>::failure(fail("duplicate field: " + name, start));
    }

    if (assignment)
    {
        auto expect_result = expect("=");
        if (auto *error = expect_result.error_if())
        {
            return Result<const EntryField *>::failure(std::move(*error));
        }
    }

    return Result<const EntryField *>::success(&*match);
}

EntryNode &EntryParser::append(EntryNode &parent, Kind kind, SourceLocation source)
{
    return parent.children.emplace_back(EntryNode{kind, source});
}

Result<void> EntryParser::value(EntryNode &node, Form form, std::string_view expected,
                                const EntryNode &parent)
{
    auto parse_value_result = parse_value(form, expected);
    if (auto *error = parse_value_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    node.value = std::move(*parse_value_result.value_if());
    auto notify_result = notify(EntryStage::Value, &node, &parent);
    if (auto *error = notify_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::success();
}

Result<void> EntryParser::close(EntryNode &node, const EntryNode *parent)
{
    auto notify_result = notify(EntryStage::Close, &node, parent);
    if (auto *error = notify_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto expect_result = expect("}");
    if (auto *error = expect_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    node.extent = span(node.source, SourceToken::Object);

    return Result<void>::success();
}

Result<void> EntryParser::variable(EntryNode &node, const EntryNode *parent)
{
    diagnose_variable_source = true;
    auto identifier_value_result = identifier_value("a variable name");
    if (auto *error = identifier_value_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    node.name = std::move(*identifier_value_result.value_if());
    auto notify_2_result = notify(EntryStage::Open, &node, parent);
    if (auto *error = notify_2_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto variable_initializer_result = variable_initializer();
    if (auto *error = variable_initializer_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    node.value = std::move(*variable_initializer_result.value_if());
    auto notify_result = notify(EntryStage::Value, &node, parent);
    if (auto *error = notify_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    diagnose_variable_source = false;

    return Result<void>::success();
}

Result<void> EntryParser::parameter(EntryNode &node)
{
    diagnose_variable_source = true;
    auto declaration_name_result = declaration_name(node, "a parameter name");
    if (auto *error = declaration_name_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto expect_result = expect("{");
    if (auto *error = expect_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    std::set<Kind> seen;
    while (!remaining().starts_with('}'))
    {
        const auto start = location();
        auto field_result = field(parameter_fields, seen);
        if (auto *error = field_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto &spec = **field_result.value_if();
        auto &child = append(node, spec.kind, start);
        if (spec.kind == Kind::Source)
        {
            auto environment_source_result = environment_source(child, node);
            if (auto *error = environment_source_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
        else
        {
            auto value_result = value(child, spec.form, spec.expected, node);
            if (auto *error = value_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
    }

    if (!seen.contains(Kind::Type))
    {
        return Result<void>::failure(fail("missing required field: type"));
    }

    auto close_result = close(node);
    if (auto *error = close_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    diagnose_variable_source = false;

    return Result<void>::success();
}

Result<void> EntryParser::environment_source(EntryNode &node, const EntryNode &parent)
{
    constexpr std::string_view env = "env";
    auto identifier_value_result = identifier_value(env);
    if (auto *error = identifier_value_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto field_name = std::move(*identifier_value_result.value_if());
    if (field_name.value != env)
    {
        return Result<void>::failure(fail("expected env here", field_name.source));
    }

    auto expect_2_result = expect("(");
    if (auto *error = expect_2_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto value_result = value(node, Form::Literal, {}, parent);
    if (auto *error = value_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto expect_result = expect(")");
    if (auto *error = expect_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::success();
}

Result<void> EntryParser::import(EntryNode &node)
{
    diagnose_variable_source = true;
    auto string_value_result = string_value();
    if (auto *error = string_value_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto path = std::move(*string_value_result.value_if());
    node.value = Located<Initializer>{ScalarLiteral{std::move(path.value)}, path.source};
    auto notify_2_result = notify(EntryStage::Value, &node);
    if (auto *error = notify_2_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto import_alias_result = import_alias();
    if (auto *error = import_alias_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    node.name = std::move(*import_alias_result.value_if());
    auto notify_result = notify(EntryStage::Open, &node);
    if (auto *error = notify_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    diagnose_variable_source = false;

    return Result<void>::success();
}

Result<Entry> parse_entry(std::string_view text, std::string_view file, const EntryObserver &observe)
{
    return EntryParser(text, file, observe).parse();
}
} // namespace dh::syntax
