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

Result<void> EntryParser::engine(EntryNode &node)
{
    auto expect_result = expect("{");
    if (auto *error = expect_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    std::set<Kind> seen;
    while (!remaining().starts_with('}'))
    {
        const auto start = location();
        auto field_result = field(engine_fields, seen);
        if (auto *error = field_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto &spec = **field_result.value_if();
        auto &child = append(node, spec.kind, start);
        if (spec.kind == Kind::Project)
        {
            auto value_result = value(child, spec.form, spec.expected, node);
            if (auto *error = value_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
        else
        {
            auto expect_value_delimiter_result = expect_value_delimiter("{", "a scene map");
            if (auto *error = expect_value_delimiter_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            auto named_fields_result = named_fields(child, Kind::Scene);
            if (auto *error = named_fields_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
    }

    if (!seen.contains(Kind::Project))
    {
        return Result<void>::failure(fail("missing required field: project"));
    }

    auto close_result = close(node);
    if (auto *error = close_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::success();
}

Result<void> EntryParser::named_fields(EntryNode &node, Kind kind)
{
    while (!remaining().starts_with('}'))
    {
        const auto start = location();
        auto &child = append(node, kind, start);
        if (kind == Kind::Header)
        {
            auto string_value_result = string_value();
            if (auto *error = string_value_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            child.name = std::move(*string_value_result.value_if());
        }
        else if (kind == Kind::Property)
        {
            auto identifier_value_result = identifier_value("an HTTP body property");
            if (auto *error = identifier_value_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            child.name = std::move(*identifier_value_result.value_if());
        }
        else
        {
            auto word_result = word();
            if (auto *error = word_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            auto name = std::move(*word_result.value_if());
            child.name = Located<std::string>{std::move(name), span(start, SourceToken::Identifier)};
        }

        auto notify_result = notify(EntryStage::Open, &child, &node);
        if (auto *error = notify_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto expect_result = expect("=");
        if (auto *error = expect_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto form = kind == Kind::Header     ? Form::Literal
                          : kind == Kind::Property ? Form::ScalarField
                                                   : Form::StringField;
        auto value_result = value(child, form, {}, node);
        if (auto *error = value_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    auto close_result = close(node);
    if (auto *error = close_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::success();
}

Result<void> EntryParser::store(EntryNode &node)
{
    auto expect_2_result = expect("{");
    if (auto *error = expect_2_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    std::set<Kind> seen;
    while (!remaining().starts_with('}'))
    {
        const auto start = location();
        auto field_result = field(store_fields, seen);
        if (auto *error = field_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto &spec = **field_result.value_if();
        auto parsed = store_field(node, spec, start);
        if (!parsed)
        {
            return parsed;
        }
    }

    auto close_result = close(node);
    if (auto *error = close_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::success();
}

Result<void> EntryParser::store_field(EntryNode &node, const EntryField &spec, SourceLocation start)
{
    if (!explicit_values() && http_field(spec.kind))
    {
        return Result<void>::failure(fail("HTTP publication requires format 2"));
    }

    if (!explicit_values() &&
        (spec.kind == Kind::Transfer || spec.kind == Kind::Latest || spec.kind == Kind::Credential))
    {
        return Result<void>::failure(fail("unknown field: " + std::string(spec.spelling)));
    }

    auto &child = append(node, spec.kind, start);
    if (spec.kind != Kind::Body && spec.kind != Kind::Headers)
    {
        const auto form = spec.kind == Kind::Provider && !explicit_values() ? Form::StringField : spec.form;
        return value(child, form, spec.expected, node);
    }

    auto opened = notify(EntryStage::Open, &child, &node);
    if (!opened)
    {
        return opened;
    }

    auto object = expect("{");
    if (!object)
    {
        return object;
    }

    return named_fields(child, spec.kind == Kind::Body ? Kind::Property : Kind::Header);
}

Result<void> EntryParser::environment(EntryNode &node)
{
    auto expect_2_result = expect("{");
    if (auto *error = expect_2_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    bool parent_seen = false;
    while (!remaining().starts_with('}'))
    {
        const auto start = location();
        auto word_2_result = word();
        if (auto *error = word_2_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto name = std::move(*word_2_result.value_if());
        const auto match = std::ranges::find(environment_members, name, &EntryField::spelling);
        if (match == std::end(environment_members))
        {
            return Result<void>::failure(fail("unknown environment member: " + name, start));
        }

        if (match->kind == Kind::Parent)
        {
            if (std::exchange(parent_seen, true))
            {
                return Result<void>::failure(fail("duplicate field: " + name, start));
            }

            auto expect_result = expect("=");
            if (auto *error = expect_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            auto value_result = value(append(node, Kind::Parent, start), Form::ReferenceField,
                                      "an environment reference", node);
            if (auto *error = value_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
        else
        {
            const auto name_start = location();
            auto word_result = word();
            if (auto *error = word_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            auto spelling = std::move(*word_result.value_if());
            auto &child = append(node, match->kind, start);
            child.name = Located<std::string>{std::move(spelling), span(name_start, SourceToken::Identifier)};
            auto notify_result = notify(EntryStage::Open, &child, &node);
            if (auto *error = notify_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            auto requirement_result = requirement(child, node);
            if (auto *error = requirement_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
    }

    auto close_result = close(node);
    if (auto *error = close_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::success();
}

Result<void> EntryParser::requirement(EntryNode &node, const EntryNode &parent)
{
    auto expect_result = expect("{");
    if (auto *error = expect_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    std::set<Kind> seen;
    while (!remaining().starts_with('}'))
    {
        auto field_result = field(version_fields, seen);
        if (auto *error = field_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto parse_value_result = parse_value(Form::StringField, {});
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
    }

    if (!seen.contains(Kind::Version))
    {
        return Result<void>::failure(fail("missing required field: version"));
    }

    auto close_result = close(node, &parent);
    if (auto *error = close_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::success();
}

Result<void> EntryParser::content_policy(EntryNode &node)
{
    auto expect_result = expect("{");
    if (auto *error = expect_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    std::set<Kind> seen;
    while (!remaining().starts_with('}'))
    {
        auto field_result = field(content_policy_fields, seen);
        if (auto *error = field_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto &spec = **field_result.value_if();
        auto &child = append(node, spec.kind, location());
        if (spec.form == Form::Literal)
        {
            auto array_result = array(child, Form::Literal, "an array of virtual path strings");
            if (auto *error = array_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            auto notify_result = notify(EntryStage::Value, &child, &node);
            if (auto *error = notify_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
        else
        {
            auto value_kind_result = value_kind();
            if (auto *error = value_kind_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            if (std::move(*value_kind_result.value_if()) != SourceToken::Identifier)
            {
                return Result<void>::failure(wrong_type(spec.expected));
            }

            auto value_result = value(child, spec.form, spec.expected, node);
            if (auto *error = value_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
    }

    auto close_result = close(node);
    if (auto *error = close_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::success();
}

Result<void> EntryParser::secret(EntryNode &node, std::string_view key, bool provider)
{
    auto expect_3_result = expect("{");
    if (auto *error = expect_3_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (provider)
    {
        auto expect_2_result = expect(key);
        if (auto *error = expect_2_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }
    else
    {
        auto identifier_value_result = identifier_value("a field name");
        if (auto *error = identifier_value_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto name = std::move(*identifier_value_result.value_if());
        if (name.value != key)
        {
            return Result<void>::failure(fail("expected " + std::string(key)));
        }
    }

    auto expect_result = expect("=");
    if (auto *error = expect_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto &child = append(node, provider ? Kind::Provider : Kind::SecretAlias, location());
    auto value_result = value(child, provider ? Form::Identifier : Form::Reference,
                              provider ? "a secret provider" : "a secret store reference", node);
    if (auto *error = value_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto close_result = close(node);
    if (auto *error = close_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::success();
}
} // namespace dh::syntax
