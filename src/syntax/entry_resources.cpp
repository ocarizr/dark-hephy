#include "entry_parser.hpp"

namespace dh::syntax
{
namespace
{
using Kind = EntryKind;
using Form = EntryValue;

constexpr EntryField engine_fields[]{
    {Kind::Project, "project", Form::StringField},
    {Kind::Scenes, "scenes", Form::StringField},
};

constexpr EntryField store_fields[]{
    {Kind::Provider, "provider", Form::Identifier, "a bare store provider ID"},
    {Kind::Path, "path", Form::StringField},
    {Kind::Transfer, "transfer", Form::Identifier, "a bare directory transfer mode"},
    {Kind::Latest, "latest", Form::Boolean},
    {Kind::Credential, "credential", Form::Reference, "a secret input reference"},
    {Kind::Endpoint, "endpoint", Form::Literal},
    {Kind::Method, "method", Form::Identifier, "post or put"},
    {Kind::Authorization, "authorization", Form::Reference, "a secret input reference"},
    {Kind::Body, "body", Form::ScalarField},
    {Kind::Headers, "headers", Form::Literal},
    {Kind::FileField, "file_field", Form::Literal},
    {Kind::MetadataField, "metadata_field", Form::Literal},
    {Kind::DigestHeader, "digest_header", Form::Literal},
    {Kind::SizeHeader, "size_header", Form::Literal},
    {Kind::Encoding, "encoding", Form::Identifier, "json"},
};

constexpr EntryField environment_members[]{
    {Kind::Parent, "extends", Form::ReferenceField},
    {Kind::Tool, "tool", Form::StringField},
    {Kind::Sdk, "sdk", Form::StringField},
};

constexpr EntryField version_fields[]{{Kind::Version, "version", Form::StringField}};

constexpr std::string_view severity_description = "a bare severity member (ignore, report or block)";
constexpr EntryField content_policy_fields[]{
    {Kind::EditorContent, "editor_content", Form::Identifier, severity_description},
    {Kind::RestrictedContent, "restricted_content", Form::Identifier, severity_description},
    {Kind::UnlistedMaps, "unlisted_maps", Form::Identifier, severity_description},
    {Kind::RestrictedPaths, "restricted_paths", Form::Literal},
    {Kind::AllowedPaths, "allowed_paths", Form::Literal},
};

bool http_field(Kind kind)
{
    return kind >= Kind::Endpoint && kind <= Kind::Encoding;
}
} // namespace

void EntryParser::engine(EntryNode &node)
{
    expect("{");
    std::set<Kind> seen;
    while (!remaining().starts_with('}'))
    {
        const auto start = location();
        const auto &spec = field(engine_fields, seen);
        auto &child = append(node, spec.kind, start);
        if (spec.kind == Kind::Project)
        {
            value(child, spec.form, spec.expected, node);
        }
        else
        {
            expect_value_delimiter("{", "a scene map");
            named_fields(child, Kind::Scene);
        }
    }

    if (!seen.contains(Kind::Project))
    {
        fail("missing required field: project");
    }

    close(node);
}

void EntryParser::named_fields(EntryNode &node, Kind kind)
{
    while (!remaining().starts_with('}'))
    {
        const auto start = location();
        auto &child = append(node, kind, start);
        if (kind == Kind::Header)
        {
            child.name = string_value();
        }
        else if (kind == Kind::Property)
        {
            child.name = identifier_value("an HTTP body property");
        }
        else
        {
            auto name = word();
            child.name = Located<std::string>{std::move(name), span(start, SourceToken::Identifier)};
        }

        notify(EntryStage::Open, &child, &node);
        expect("=");
        const auto form = kind == Kind::Header     ? Form::Literal
                          : kind == Kind::Property ? Form::ScalarField
                                                   : Form::StringField;
        value(child, form, {}, node);
    }

    close(node);
}

void EntryParser::store(EntryNode &node)
{
    expect("{");
    std::set<Kind> seen;
    while (!remaining().starts_with('}'))
    {
        const auto start = location();
        const auto &spec = field(store_fields, seen);
        if (!explicit_values() && http_field(spec.kind))
        {
            fail("HTTP publication requires format 2");
        }

        if (!explicit_values() &&
            (spec.kind == Kind::Transfer || spec.kind == Kind::Latest || spec.kind == Kind::Credential))
        {
            fail("unknown field: " + std::string(spec.spelling));
        }

        auto &child = append(node, spec.kind, start);
        if (spec.kind == Kind::Body || spec.kind == Kind::Headers)
        {
            notify(EntryStage::Open, &child, &node);
            expect("{");
            named_fields(child, spec.kind == Kind::Body ? Kind::Property : Kind::Header);
        }
        else
        {
            const auto form =
                spec.kind == Kind::Provider && !explicit_values() ? Form::StringField : spec.form;
            value(child, form, spec.expected, node);
        }
    }

    close(node);
}

void EntryParser::environment(EntryNode &node)
{
    expect("{");
    bool parent_seen = false;
    while (!remaining().starts_with('}'))
    {
        const auto start = location();
        const auto name = word();
        const auto match = std::ranges::find(environment_members, name, &EntryField::spelling);
        if (match == std::end(environment_members))
        {
            fail("unknown environment member: " + name, start);
        }

        if (match->kind == Kind::Parent)
        {
            if (std::exchange(parent_seen, true))
            {
                fail("duplicate field: " + name, start);
            }

            expect("=");
            value(append(node, Kind::Parent, start), Form::ReferenceField, "an environment reference", node);
        }
        else
        {
            const auto name_start = location();
            auto spelling = word();
            auto &child = append(node, match->kind, start);
            child.name = Located<std::string>{std::move(spelling), span(name_start, SourceToken::Identifier)};
            notify(EntryStage::Open, &child, &node);
            requirement(child, node);
        }
    }

    close(node);
}

void EntryParser::requirement(EntryNode &node, const EntryNode &parent)
{
    expect("{");
    std::set<Kind> seen;
    while (!remaining().starts_with('}'))
    {
        field(version_fields, seen);
        node.value = parse_value(Form::StringField, {});
        notify(EntryStage::Value, &node, &parent);
    }

    if (!seen.contains(Kind::Version))
    {
        fail("missing required field: version");
    }

    close(node, &parent);
}

void EntryParser::content_policy(EntryNode &node)
{
    expect("{");
    std::set<Kind> seen;
    while (!remaining().starts_with('}'))
    {
        const auto &spec = field(content_policy_fields, seen);
        auto &child = append(node, spec.kind, location());
        if (spec.form == Form::Literal)
        {
            array(child, Form::Literal, "an array of virtual path strings");
            notify(EntryStage::Value, &child, &node);
        }
        else
        {
            if (value_kind() != SourceToken::Identifier)
            {
                wrong_type(spec.expected);
            }

            value(child, spec.form, spec.expected, node);
        }
    }

    close(node);
}

void EntryParser::secret(EntryNode &node, std::string_view key, bool provider)
{
    expect("{");
    if (provider)
    {
        expect(key);
    }
    else if (identifier_value("a field name").value != key)
    {
        fail("expected " + std::string(key));
    }

    expect("=");
    auto &child = append(node, provider ? Kind::Provider : Kind::SecretAlias, location());
    value(child, provider ? Form::Identifier : Form::Reference,
          provider ? "a secret provider" : "a secret store reference", node);
    close(node);
}
} // namespace dh::syntax
