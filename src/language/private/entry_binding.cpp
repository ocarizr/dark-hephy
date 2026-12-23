#include "entry_projection.hpp"
#include <platform_contracts/legacy/paths.hpp>
#include <syntax/grammar.hpp>
#include <utility>

namespace dh::language
{
namespace
{
using Kind = EntryKind;
using Stage = EntryStage;

bool portable_environment_name(std::string_view name)
{
    const auto letter = [](char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_'; };
    return !name.empty() && letter(name.front()) &&
           std::ranges::all_of(name, [&](char c) { return letter(c) || (c >= '0' && c <= '9'); });
}
} // namespace

EntryProjection::EntryProjection(std::string_view file, Imports &imports, FieldReads &reads)
    : file(file), imports(imports), reads(reads)
{
}

Result<void> EntryProjection::receive(const EntryEvent &event)
{
    if (event.stage == Stage::Edition)
    {
        result.edition = event.edition;
        return Result<void>::success();
    }

    if (event.stage == Stage::End)
    {
        return require_engine(event);
    }

    if (!event.root || !event.node)
    {
        return Result<void>::failure({ErrorCode::InvalidState, "Expected a root entry declaration"});
    }

    switch (event.root->kind)
    {
    case Kind::Engine:
        return engine(event);
    case Kind::Store:
        return store(event);
    case Kind::ContentPolicy:
        return content_policy(event);
    case Kind::SecretStore:
    case Kind::SecretInput:
        return secret(event);
    case Kind::Environment:
        return environment(event);
    case Kind::Pipeline:
        return pipeline(event);
    case Kind::Variable:
    case Kind::Parameter:
        return binding(event, result.globals);
    case Kind::Import:
        return import(event);
    default:
        return Result<void>::failure({ErrorCode::InvalidState, "Expected a root entry declaration"});
    }
}

Definition EntryProjection::finish()
{
    return std::move(result);
}

Error EntryProjection::error(const EntryEvent &event, std::string_view message,
                             std::optional<SourceLocation> source) const
{
    const auto location = source.value_or(event.cursor);
    return {ErrorCode::InvalidInput, event.file_diagnostic
                                         ? syntax::variable_diagnostic({location, std::string(file)}, message)
                                         : at_source(location, message)};
}

Result<std::string> EntryProjection::spelling(const Located<Initializer> &value)
{
    if (const auto *bare = std::get_if<BareInitializer>(&value.value))
    {
        return Result<std::string>::success(bare->spelling);
    }

    if (const auto *reference = std::get_if<Located<std::string>>(&value.value))
    {
        return Result<std::string>::success(reference->value);
    }

    if (const auto *scalar = std::get_if<ScalarLiteral>(&value.value))
    {
        if (const auto *string_value = std::get_if<std::string>(scalar))
        {
            return Result<std::string>::success(*string_value);
        }
    }

    return Result<std::string>::failure({ErrorCode::InvalidState, "Expected a string field"});
}

Result<bool> EntryProjection::read_boolean(const Located<Initializer> &value)
{
    if (const auto *scalar = std::get_if<ScalarLiteral>(&value.value))
    {
        if (const auto *flag = std::get_if<bool>(scalar))
        {
            return Result<bool>::success(*flag);
        }
    }

    return Result<bool>::failure({ErrorCode::InvalidState, "Expected a boolean field"});
}

bool EntryProjection::deferred(const Located<Initializer> &value)
{
    if (const auto *reference = std::get_if<VariableReference>(&value.value))
    {
        reads.emplace(value.source.byte, *reference);
        return true;
    }

    if (const auto *interpolation = std::get_if<StringTemplate>(&value.value))
    {
        reads.emplace(value.source.byte, *interpolation);
        return true;
    }

    return false;
}

Result<Located<std::string>> EntryProjection::string(const Located<Initializer> &value)
{
    if (deferred(value))
    {
        return Result<Located<std::string>>::success(Located<std::string>{std::string{}, value.source});
    }

    auto spelling_result = spelling(value);
    if (auto *error = spelling_result.error_if())
    {
        return Result<Located<std::string>>::failure(std::move(*error));
    }

    return Result<Located<std::string>>::success(
        Located<std::string>{std::move(*spelling_result.value_if()), value.source});
}

Result<void> EntryProjection::require_engine(const EntryEvent &event)
{
    if (!result.engine.provider.empty())
    {
        return Result<void>::success();
    }

    if (result.edition != DefinitionEdition::Format2 || result.pipelines.empty() ||
        !std::ranges::all_of(result.pipelines, [](const auto &entry) {
            const auto &steps = entry.second.steps;
            return !steps.empty() && steps.front().operation == Operation::UgsUpdate;
        }))
    {
        return Result<void>::failure(error(event, "missing engine declaration"));
    }

    result.engine.provider = "unreal";

    return Result<void>::success();
}

Result<void> EntryProjection::engine(const EntryEvent &event)
{
    const auto &node = *event.node;
    if (event.stage == Stage::Keyword && !result.engine.provider.empty())
    {
        if (event.edition == DefinitionEdition::Format1)
        {
            return Result<void>::failure(error(event, "unknown or duplicate declaration: engine"));
        }

        return Result<void>::failure(
            error(event, "duplicate engine declaration", SourceLocation{node.source.byte}));
    }

    if (event.stage == Stage::Open)
    {
        if (node.kind == Kind::Engine)
        {
            result.engine.provider = node.name->value;
            if (event.edition == DefinitionEdition::Format2)
            {
                result.engine.provider_source = node.name->source;
            }
        }
        else if (node.kind == Kind::Scene && result.engine.scenes.contains(node.name->value))
        {
            return Result<void>::failure(
                error(event, "duplicate scene alias: " + node.name->value, node.source));
        }
    }
    else if (event.stage == Stage::Value)
    {
        auto engine_field_result = engine_field(event);
        if (auto *error = engine_field_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    return Result<void>::success();
}

Result<void> EntryProjection::engine_field(const EntryEvent &event)
{
    const auto &node = *event.node;
    if (node.kind == Kind::Scene)
    {
        auto string_2_result = string(*node.value);
        if (auto *error = string_2_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        result.engine.scenes.emplace(node.name->value, std::move(*string_2_result.value_if()));
        return Result<void>::success();
    }

    auto string_result = string(*node.value);
    if (auto *error = string_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto project = std::move(*string_result.value_if());
    if (project.value.empty() && project.source.token != SourceToken::VariableReference &&
        project.source.token != SourceToken::StringTemplate)
    {
        return Result<void>::failure(error(event, "expected a project path", project.source));
    }

    result.engine.project = std::move(project.value);
    if (event.edition == DefinitionEdition::Format2)
    {
        result.engine.project_source = project.source;
    }

    return Result<void>::success();
}

Result<void> EntryProjection::binding(const EntryEvent &event, VariableScope &scope)
{
    const auto &node = *event.node;
    if (event.stage == Stage::Open)
    {
        const auto &name = *node.name;
        if (!scope.try_emplace(name.value, Variable{{name.source, std::string(file)}, {}, {}}).second)
        {
            return Result<void>::failure(
                error(event, "duplicate variable '" + name.value + "'", name.source));
        }
    }
    else if (event.stage == Stage::Value)
    {
        if (node.kind == Kind::Variable)
        {
            const auto found = scope.find(node.name->value);
            if (found == scope.end())
            {
                return Result<void>::failure({ErrorCode::InvalidState, "Missing variable declaration"});
            }

            auto set_initializer_2_result = set_initializer(found->second, *node.value, file);
            if (auto *error = set_initializer_2_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
        else
        {
            const auto found = scope.find(event.root->name->value);
            if (found == scope.end())
            {
                return Result<void>::failure({ErrorCode::InvalidState, "Missing parameter declaration"});
            }

            auto parameter_field_result = parameter_field(event, found->second);
            if (auto *error = parameter_field_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
    }
    else if (event.stage == Stage::Close && node.kind == Kind::Parameter)
    {
        const auto initializer = std::ranges::find(node.children, Kind::Default, &EntryNode::kind);
        if (initializer != node.children.end())
        {
            const auto found = scope.find(node.name->value);
            if (found == scope.end())
            {
                return Result<void>::failure({ErrorCode::InvalidState, "Missing parameter declaration"});
            }

            auto set_initializer_result = set_initializer(found->second, *initializer->value, file);
            if (auto *error = set_initializer_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
    }

    return Result<void>::success();
}

Result<void> EntryProjection::parameter_field(const EntryEvent &event, Variable &parameter)
{
    const auto &node = *event.node;
    if (node.kind == Kind::Type)
    {
        auto spelling_result = spelling(*node.value);
        if (auto *error = spelling_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto name = std::move(*spelling_result.value_if());
        parameter.declared_type = parameter_type(name);
        if (!parameter.declared_type)
        {
            return Result<void>::failure(
                error(event, "unknown parameter type '" + name + "'", node.value->source));
        }
    }
    else if (node.kind == Kind::Source)
    {
        auto string_result = string(*node.value);
        if (auto *error = string_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto name = std::move(*string_result.value_if());
        if (!portable_environment_name(name.value))
        {
            return Result<void>::failure(
                error(event, "expected a portable environment variable name", name.source));
        }

        parameter.environment_source = std::move(name);
    }

    return Result<void>::success();
}

Result<void> EntryProjection::import(const EntryEvent &event)
{
    const auto &node = *event.node;
    if (event.stage == Stage::Value)
    {
        auto string_result = string(*node.value);
        if (auto *error = string_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto path = std::move(*string_result.value_if());
        auto checked_module_path_result = checked_module_path(path, file);
        if (auto *error = checked_module_path_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        pending_import = {std::move(*checked_module_path_result.value_if()),
                          {path.source, std::string(file)}};
    }
    else if (event.stage == Stage::Open)
    {
        auto insert_import_result = insert_import(imports, *node.name, std::move(pending_import));
        if (auto *error = insert_import_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    return Result<void>::success();
}

Result<Definition> read_entry(std::string_view text, std::string_view file, Imports &imports,
                              FieldReads &reads)
{
    EntryProjection projection(file, imports, reads);
    auto parse_entry_result =
        syntax::parse_entry(text, file, [&](const EntryEvent &event) { return projection.receive(event); });
    if (auto *error = parse_entry_result.error_if())
    {
        return Result<Definition>::failure(std::move(*error));
    }

    return Result<Definition>::success(projection.finish());
}
} // namespace dh::language
