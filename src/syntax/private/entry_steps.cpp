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

bool supports_build_field(const EntryNode &node, Kind kind, bool format_two)
{
    if (requires_format_two_package(kind))
    {
        return format_two && node.operation == Operation::Package;
    }

    return node.operation != Operation::Build || !is_package_only(kind);
}

bool needs_format_two(Operation operation)
{
    return operation == Operation::EditorBundle || operation == Operation::UgsUpdate ||
           operation == Operation::ConsumeSecret;
}
} // namespace

Result<void> EntryParser::pipeline(EntryNode &node)
{
    auto expect_2_result = expect("{");
    if (auto *error = expect_2_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    bool has_step = false;
    bool environment_seen = false;
    while (!remaining().starts_with('}'))
    {
        const auto start = location();
        auto word_result = word();
        if (auto *error = word_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto spelling = std::move(*word_result.value_if());
        if (explicit_values() && spelling == variable_keyword)
        {
            auto variable_result = variable(append(node, Kind::Variable, start), &node);
            if (auto *error = variable_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            continue;
        }

        if (explicit_values() && spelling == "parameter")
        {
            return Result<void>::failure(
                variable_error("parameter declarations are only allowed in the entry file", start));
        }

        if (spelling == "environment")
        {
            auto environment = pipeline_environment(node, start, environment_seen);
            if (!environment)
            {
                return environment;
            }

            continue;
        }

        auto parsed = pipeline_step(node, spelling, start);
        if (!parsed)
        {
            return parsed;
        }

        has_step = true;
    }

    if (!has_step)
    {
        return Result<void>::failure(fail("empty pipeline"));
    }

    auto close_result = close(node);
    if (auto *error = close_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::success();
}

Result<void> EntryParser::pipeline_environment(EntryNode &node, SourceLocation start, bool &seen)
{
    if (std::exchange(seen, true))
    {
        return Result<void>::failure(fail("duplicate field: environment", start));
    }

    auto assignment = expect("=");
    if (!assignment)
    {
        return assignment;
    }

    return value(append(node, Kind::Parent, start), Form::ReferenceField, "an environment reference", node);
}

Result<void> EntryParser::pipeline_step(EntryNode &node, std::string_view spelling, SourceLocation start)
{
    const auto op = std::ranges::find(operations, spelling, &OperationSpec::spelling);
    if (op == std::end(operations) || !op->allowed_in_pipeline)
    {
        return Result<void>::failure(fail("unsupported operation: " + std::string(spelling), start));
    }

    auto &child = append(node, Kind::Step, span(start, SourceToken::Identifier));
    child.operation = op->operation;
    return step(child, node);
}

Result<void> EntryParser::step(EntryNode &node, const EntryNode &parent)
{
    const auto operation = *node.operation;
    if (!explicit_values() && needs_format_two(operation))
    {
        auto operation_name_result = operation_name(operation);
        if (auto *error = operation_name_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto name = std::move(*operation_name_result.value_if());
        return Result<void>::failure(fail(std::string(name) + " requires format 2", {node.source.byte}));
    }

    auto notify_result = notify(EntryStage::Open, &node, &parent);
    if (auto *error = notify_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    switch (operation)
    {
    case Operation::Build:
    case Operation::Package:
        return remaining().starts_with('{') ? build_options(node) : Result<void>::success();
    case Operation::EditorBundle:
        return bundle(node);
    case Operation::UgsUpdate:
        return channel(node);
    case Operation::Publish:
        return publish(node);
    case Operation::ConsumeSecret:
        return secret(node, "input", false);
    case Operation::Setup:
        if (remaining().starts_with('{'))
        {
            return Result<void>::failure(fail("setup is a bare operation"));
        }

        return Result<void>::success();
    default:
        return Result<void>::success();
    }
}

Result<void> EntryParser::build_options(EntryNode &node)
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
        auto field_result = field(build_fields, seen, !explicit_values());
        if (auto *error = field_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto &spec = **field_result.value_if();
        if (!supports_build_field(node, spec.kind, explicit_values()))
        {
            return Result<void>::failure(fail("unknown field: " + std::string(spec.spelling), start));
        }

        if (explicit_values())
        {
            auto expect_result = expect("=");
            if (auto *error = expect_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }

        auto &child = append(node, spec.kind, start);
        if (spec.kind == Kind::Scenes)
        {
            auto array_result = array(child, Form::ReferenceField, spec.expected);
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

Result<void> EntryParser::publish(EntryNode &node)
{
    auto expect_result = expect("{");
    if (auto *error = expect_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    std::set<Kind> seen;
    while (!explicit_values() || !remaining().starts_with('}'))
    {
        const auto start = location();
        auto field_result = field(publish_fields, seen);
        if (auto *error = field_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto &spec = **field_result.value_if();
        if (!explicit_values() && spec.kind == Kind::Archive)
        {
            return Result<void>::failure(fail("unknown field: archive"));
        }

        auto value_result = value(append(node, spec.kind, start), spec.form, spec.expected, node);
        if (auto *error = value_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (!explicit_values())
        {
            break;
        }
    }

    if (!seen.contains(Kind::To))
    {
        return Result<void>::failure(fail("missing required field: to"));
    }

    auto close_result = close(node);
    if (auto *error = close_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::success();
}

Result<void> EntryParser::bundle(EntryNode &node)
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
        auto field_result = field(bundle_fields, seen);
        if (auto *error = field_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto &spec = **field_result.value_if();
        auto value_result = value(append(node, spec.kind, start), spec.form, spec.expected, node);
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

    if (!seen.contains(Kind::Format))
    {
        return Result<void>::failure(fail("editor_bundle requires format = ugs"));
    }

    return Result<void>::success();
}

Result<void> EntryParser::channel(EntryNode &node)
{
    auto expect_3_result = expect("{");
    if (auto *error = expect_3_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto expect_2_result = expect("channel");
    if (auto *error = expect_2_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto expect_result = expect("=");
    if (auto *error = expect_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto &child = append(node, Kind::Channel, location());
    auto value_result = value(child, Form::Identifier, "a bare UGS update channel (live or preview)", node);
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
