#include "entry_parser.hpp"

namespace dh::syntax
{
namespace
{
using Kind = EntryKind;
using Form = EntryValue;

constexpr EntryField build_fields[]{
    {Kind::Role, "role", Form::EnumField, "a bare role member"},
    {Kind::Configuration, "configuration", Form::EnumField, "a bare configuration member"},
    {Kind::Platform, "platform", Form::EnumField, "a bare platform member"},
    {Kind::Target, "target", Form::StringField},
    {Kind::Scenes, "scenes", Form::ReferenceField, "an array of scene references"},
    {Kind::Boot, "boot", Form::ReferenceField, "a scene reference"},
    {Kind::Strict, "strict", Form::BooleanField},
    {Kind::Name, "name", Form::StringField},
    {Kind::Archive, "archive", Form::Identifier, "a bare archive format"},
    {Kind::Policy, "content_policy", Form::ReferenceField, "a content_policy reference"},
    {Kind::Container, "container", Form::Identifier, "a bare container mode"},
};

constexpr EntryField publish_fields[]{
    {Kind::To, "to", Form::ReferenceField, "a store reference"},
    {Kind::Archive, "archive", Form::Identifier, "a bare archive format"},
};

constexpr EntryField bundle_fields[]{
    {Kind::Format, "format", Form::LegacyIdentifier},
    {Kind::Name, "name", Form::StringField},
};

bool is_package_only(Kind kind)
{
    return kind == Kind::Scenes || kind == Kind::Boot || kind == Kind::Strict;
}

bool requires_format_two_package(Kind kind)
{
    return kind == Kind::Name || kind == Kind::Archive || kind == Kind::Policy || kind == Kind::Container;
}
} // namespace

void EntryParser::pipeline(EntryNode &node)
{
    expect("{");
    bool has_step = false;
    bool environment_seen = false;
    while (!remaining().starts_with('}'))
    {
        const auto start = location();
        const auto spelling = word();
        if (explicit_values() && spelling == variable_keyword)
        {
            variable(append(node, Kind::Variable, start), &node);
            continue;
        }

        if (explicit_values() && spelling == "parameter")
        {
            variable_error("parameter declarations are only allowed in the entry file", start);
        }

        if (spelling == "environment")
        {
            if (std::exchange(environment_seen, true))
            {
                fail("duplicate field: " + spelling, start);
            }

            expect("=");
            value(append(node, Kind::Parent, start), Form::ReferenceField, "an environment reference", node);
            continue;
        }

        const auto op = std::ranges::find(operations, spelling, &OperationSpec::spelling);
        if (op == std::end(operations) || !op->allowed_in_pipeline)
        {
            fail("unsupported operation: " + spelling, start);
        }

        auto &child = append(node, Kind::Step, span(start, SourceToken::Identifier));
        child.operation = op->operation;
        step(child, node);
        has_step = true;
    }

    if (!has_step)
    {
        fail("empty pipeline");
    }

    close(node);
}

void EntryParser::step(EntryNode &node, const EntryNode &parent)
{
    const auto operation = *node.operation;
    if (!explicit_values() && (operation == Operation::EditorBundle || operation == Operation::UgsUpdate ||
                               operation == Operation::ConsumeSecret))
    {
        fail(std::string(operation_name(operation)) + " requires format 2", {node.source.byte});
    }

    notify(EntryStage::Open, &node, &parent);
    switch (operation)
    {
    case Operation::Build:
    case Operation::Package:
        if (remaining().starts_with('{'))
        {
            build_options(node);
        }

        break;
    case Operation::EditorBundle:
        bundle(node);
        break;
    case Operation::UgsUpdate:
        channel(node);
        break;
    case Operation::Publish:
        publish(node);
        break;
    case Operation::ConsumeSecret:
        secret(node, "input", false);
        break;
    case Operation::Setup:
        if (remaining().starts_with('{'))
        {
            fail("setup is a bare operation");
        }

        break;
    default:
        break;
    }
}

void EntryParser::build_options(EntryNode &node)
{
    expect("{");
    std::set<Kind> seen;
    while (!remaining().starts_with('}'))
    {
        const auto start = location();
        const auto &spec = field(build_fields, seen, !explicit_values());
        if ((requires_format_two_package(spec.kind) &&
             (!explicit_values() || node.operation != Operation::Package)) ||
            (node.operation == Operation::Build && is_package_only(spec.kind)))
        {
            fail("unknown field: " + std::string(spec.spelling), start);
        }

        if (explicit_values())
        {
            expect("=");
        }

        auto &child = append(node, spec.kind, start);
        if (spec.kind == Kind::Scenes)
        {
            array(child, Form::ReferenceField, spec.expected);
            notify(EntryStage::Value, &child, &node);
        }
        else
        {
            value(child, spec.form, spec.expected, node);
        }
    }

    close(node);
}

void EntryParser::publish(EntryNode &node)
{
    expect("{");
    std::set<Kind> seen;
    while (!explicit_values() || !remaining().starts_with('}'))
    {
        const auto start = location();
        const auto &spec = field(publish_fields, seen);
        if (!explicit_values() && spec.kind == Kind::Archive)
        {
            fail("unknown field: archive");
        }

        value(append(node, spec.kind, start), spec.form, spec.expected, node);
        if (!explicit_values())
        {
            break;
        }
    }

    if (!seen.contains(Kind::To))
    {
        fail("missing required field: to");
    }

    close(node);
}

void EntryParser::bundle(EntryNode &node)
{
    expect("{");
    std::set<Kind> seen;
    while (!remaining().starts_with('}'))
    {
        const auto start = location();
        const auto &spec = field(bundle_fields, seen);
        value(append(node, spec.kind, start), spec.form, spec.expected, node);
    }

    close(node);
    if (!seen.contains(Kind::Format))
    {
        fail("editor_bundle requires format = ugs");
    }
}

void EntryParser::channel(EntryNode &node)
{
    expect("{");
    expect("channel");
    expect("=");
    auto &child = append(node, Kind::Channel, location());
    value(child, Form::Identifier, "a bare UGS update channel (live or preview)", node);
    close(node);
}
} // namespace dh::syntax
