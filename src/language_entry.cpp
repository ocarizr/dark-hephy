#include "language_entry_projection.hpp"
#include "paths.hpp"
#include <darkhephy/syntax/grammar.hpp>
#include <stdexcept>
#include <utility>

namespace dh::syntax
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

void EntryProjection::receive(const EntryEvent &event)
{
    if (event.stage == Stage::Edition)
    {
        result.edition = event.edition;
        return;
    }

    if (event.stage == Stage::End)
    {
        require_engine(event);
        return;
    }

    switch (event.root->kind)
    {
    case Kind::Engine:
        engine(event);
        break;
    case Kind::Store:
        store(event);
        break;
    case Kind::ContentPolicy:
        content_policy(event);
        break;
    case Kind::SecretStore:
    case Kind::SecretInput:
        secret(event);
        break;
    case Kind::Environment:
        environment(event);
        break;
    case Kind::Pipeline:
        pipeline(event);
        break;
    case Kind::Variable:
    case Kind::Parameter:
        binding(event, result.globals);
        break;
    case Kind::Import:
        import(event);
        break;
    default:
        throw std::logic_error("Expected a root entry declaration");
    }
}

Definition EntryProjection::finish()
{
    return std::move(result);
}

[[noreturn]] void EntryProjection::error(const EntryEvent &event, std::string_view message,
                                         std::optional<SourceLocation> source) const
{
    const auto location = source.value_or(event.cursor);
    throw std::invalid_argument(event.file_diagnostic
                                    ? variable_diagnostic({location, std::string(file)}, message)
                                    : at_source(location, message));
}

std::string EntryProjection::spelling(const Located<Initializer> &value)
{
    if (const auto *bare = std::get_if<BareInitializer>(&value.value))
    {
        return bare->spelling;
    }

    if (const auto *reference = std::get_if<Located<std::string>>(&value.value))
    {
        return reference->value;
    }

    return std::get<std::string>(std::get<ScalarLiteral>(value.value));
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

Located<std::string> EntryProjection::string(const Located<Initializer> &value)
{
    return {deferred(value) ? std::string{} : spelling(value), value.source};
}

void EntryProjection::require_engine(const EntryEvent &event)
{
    if (!result.engine.provider.empty())
    {
        return;
    }

    if (result.edition != DefinitionEdition::Format2 || result.pipelines.empty() ||
        !std::ranges::all_of(result.pipelines, [](const auto &entry) {
            const auto &steps = entry.second.steps;
            return !steps.empty() && steps.front().operation == Operation::UgsUpdate;
        }))
    {
        error(event, "missing engine declaration");
    }

    result.engine.provider = "unreal";
}

void EntryProjection::engine(const EntryEvent &event)
{
    const auto &node = *event.node;
    if (event.stage == Stage::Keyword && !result.engine.provider.empty())
    {
        if (event.edition == DefinitionEdition::Format1)
        {
            error(event, "unknown or duplicate declaration: engine");
        }

        error(event, "duplicate engine declaration", SourceLocation{node.source.byte});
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
            error(event, "duplicate scene alias: " + node.name->value, node.source);
        }
    }
    else if (event.stage == Stage::Value)
    {
        engine_field(event);
    }
}

void EntryProjection::engine_field(const EntryEvent &event)
{
    const auto &node = *event.node;
    if (node.kind == Kind::Scene)
    {
        result.engine.scenes.emplace(node.name->value, string(*node.value));
        return;
    }

    auto project = string(*node.value);
    if (project.value.empty() && project.source.token != SourceToken::VariableReference &&
        project.source.token != SourceToken::StringTemplate)
    {
        error(event, "expected a project path", project.source);
    }

    result.engine.project = std::move(project.value);
    if (event.edition == DefinitionEdition::Format2)
    {
        result.engine.project_source = project.source;
    }
}

void EntryProjection::binding(const EntryEvent &event, VariableScope &scope)
{
    const auto &node = *event.node;
    if (event.stage == Stage::Open)
    {
        const auto &name = *node.name;
        if (!scope.try_emplace(name.value, Variable{{name.source, std::string(file)}, {}, {}}).second)
        {
            error(event, "duplicate variable '" + name.value + "'", name.source);
        }
    }
    else if (event.stage == Stage::Value)
    {
        if (node.kind == Kind::Variable)
        {
            set_initializer(scope.at(node.name->value), *node.value, file);
        }
        else
        {
            parameter_field(event, scope.at(event.root->name->value));
        }
    }
    else if (event.stage == Stage::Close && node.kind == Kind::Parameter)
    {
        const auto initializer = std::ranges::find(node.children, Kind::Default, &EntryNode::kind);
        if (initializer != node.children.end())
        {
            set_initializer(scope.at(node.name->value), *initializer->value, file);
        }
    }
}

void EntryProjection::parameter_field(const EntryEvent &event, Variable &parameter)
{
    const auto &node = *event.node;
    if (node.kind == Kind::Type)
    {
        const auto name = spelling(*node.value);
        parameter.declared_type = parameter_type(name);
        if (!parameter.declared_type)
        {
            error(event, "unknown parameter type '" + name + "'", node.value->source);
        }
    }
    else if (node.kind == Kind::Source)
    {
        auto name = string(*node.value);
        if (!portable_environment_name(name.value))
        {
            error(event, "expected a portable environment variable name", name.source);
        }

        parameter.environment_source = std::move(name);
    }
}

namespace
{
[[noreturn]] void variable_issue(std::string_view file, SourceLocation source, std::string_view message)
{
    throw std::invalid_argument(variable_diagnostic({source, std::string(file)}, message));
}

std::filesystem::path checked_module_path(const Located<std::string> &path, std::string_view file)
{
    constexpr std::string_view extension = ".dh";
    auto relative = from_utf8(path.value);
    if (relative.has_root_path() || relative.extension() != extension)
    {
        variable_issue(file, path.source, "expected a relative .dh module path");
    }

    return relative;
}

void insert_import(Imports &imports, const Located<std::string> &alias, ModuleImport import)
{
    if (!imports.try_emplace(alias.value, std::move(import)).second)
    {
        variable_issue(import.source.file, alias.source, "duplicate module alias '" + alias.value + "'");
    }
}
} // namespace

void EntryProjection::import(const EntryEvent &event)
{
    const auto &node = *event.node;
    if (event.stage == Stage::Value)
    {
        const auto path = string(*node.value);
        pending_import = {checked_module_path(path, file), {path.source, std::string(file)}};
    }
    else if (event.stage == Stage::Open)
    {
        insert_import(imports, *node.name, std::move(pending_import));
    }
}

void read_module_declarations(std::string_view text, std::string_view file, VariableScope &scope,
                              Imports &imports)
{
    ModuleImport pending;
    parse_module(
        text, file,
        {
            .prefix =
                [&](ModuleDeclaration kind, const Located<std::string> &prefix) {
                    if (kind == ModuleDeclaration::Import)
                    {
                        pending = {checked_module_path(prefix, file), {prefix.source, std::string(file)}};
                    }
                    else if (scope.contains(prefix.value))
                    {
                        variable_issue(file, prefix.source, "duplicate variable '" + prefix.value + "'");
                    }
                },
            .member =
                [&](const ModuleMember &member) {
                    if (const auto *import = std::get_if<ImportDeclaration>(&member))
                    {
                        insert_import(imports, import->alias, std::move(pending));
                        return;
                    }

                    const auto &let = std::get<VariableDeclaration>(member);
                    Variable variable{{let.name.source, std::string(file)}, {}, {}, let.exported};
                    set_initializer(variable, let.initializer, file);
                    scope.emplace(let.name.value, std::move(variable));
                },
        });
}

Definition read_entry(std::string_view text, std::string_view file, Imports &imports, FieldReads &reads)
{
    EntryProjection projection(file, imports, reads);
    parse_entry(text, file, [&](const EntryEvent &event) { projection.receive(event); });
    return projection.finish();
}
} // namespace dh::syntax
