#include "binding_context.hpp"
#include <algorithm>
#include <environment/requirements_and_recipes.hpp>
#include <type_traits>
#include <utility>

namespace dh::language
{
namespace
{
bool deferred_string(SourceLocation source)
{
    return source.token == SourceToken::VariableReference || source.token == SourceToken::StringTemplate;
}

class FieldBinder
{
  public:
    FieldBinder(const Definition &file, const std::string &source_file, const FieldReads &reads,
                const BoundImports &imports, const VariableScope &scope,
                const VariableScope *globals = nullptr)
        : file(file), source_file(source_file), reads(reads), imports(imports), scope(scope), globals(globals)
    {
    }

    template <typename T> Result<void> bind(std::optional<Located<T>> &field, ValueType expected) const
    {
        if (field)
        {
            auto bind_result = bind(*field, expected);
            if (auto *error = bind_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }

        return Result<void>::success();
    }

    template <typename T> Result<void> bind(Located<T> &field, ValueType expected) const
    {
        if (!deferred_string(field.source))
        {
            return Result<void>::success();
        }

        const auto read = reads.find(field.source.byte);
        if (read == reads.end())
        {
            return Result<void>::failure({ErrorCode::InvalidState, "Missing deferred field read"});
        }

        const auto *reference = std::get_if<VariableReference>(&read->second);
        const auto source = reference ? reference->source : VariableSource{field.source, source_file};
        auto read_value_result = read_value(read->second);
        if (auto *error = read_value_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto value = std::move(*read_value_result.value_if());
        auto require_type_result = require_type(value, expected, source);
        if (auto *error = require_type_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (std::holds_alternative<UnboundInput>(value))
        {
            field.source.token = SourceToken::UnboundInput;
            return Result<void>::success();
        }

        auto assign_bound_result = assign_bound(field, value, source);
        if (auto *error = assign_bound_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        return Result<void>::success();
    }

    template <typename T>
    Result<void> assign_bound(Located<T> &field, const VariableValue &value,
                              const VariableSource &source) const
    {
        if constexpr (std::is_same_v<T, environment::RecipeId> || std::is_same_v<T, content::PolicyId> ||
                      std::is_same_v<T, SceneId> || std::is_same_v<T, std::string>)
        {
            if (const auto *resource = std::get_if<ResourceValue>(&value))
            {
                field.value = {resource->name};
                return Result<void>::success();
            }
        }

        if constexpr (std::is_same_v<T, environment::Version>)
        {
            if (const auto *text = std::get_if<std::string>(&value))
            {
                const auto version = environment::parse_version(*text);
                if (!version)
                {
                    return Result<void>::failure(binding_error(
                        source, "expected a version with one to four unsigned 32-bit decimal components"));
                }

                field.value = *version;
                return Result<void>::success();
            }
        }
        else if constexpr (!std::is_same_v<T, environment::RecipeId> &&
                           !std::is_same_v<T, content::PolicyId> && !std::is_same_v<T, SceneId>)
        {
            if (const auto *member = std::get_if<T>(&value))
            {
                field.value = *member;
                return Result<void>::success();
            }
        }

        return Result<void>::failure({ErrorCode::InvalidState, "Unexpected bound field value"});
    }

    Result<void> bind_package_name(std::optional<Located<PackageName>> &name) const
    {
        if (!name || !deferred_string(name->source))
        {
            return Result<void>::success();
        }

        auto &field = *name;

        const auto read = reads.find(field.source.byte);
        if (read == reads.end())
        {
            return Result<void>::failure({ErrorCode::InvalidState, "Missing deferred package name"});
        }

        if (const auto *reference = std::get_if<VariableReference>(&read->second))
        {
            auto expand_2_result = expand_package_name(field, *reference, true);
            if (auto *error = expand_2_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            return Result<void>::success();
        }

        const auto *text = std::get_if<StringTemplate>(&read->second);
        if (!text)
        {
            return Result<void>::failure(
                {ErrorCode::InvalidState, "Expected a deferred package name template"});
        }

        const auto &value = *text;
        size_t start = 0;
        for (const auto &[offset, reference] : value.interpolations)
        {
            if (offset < start || offset > value.literal.size())
            {
                return Result<void>::failure({ErrorCode::InvalidState, "Invalid interpolation offset"});
            }

            field.value.literal.append(value.literal, start, offset - start);
            auto expand_result = expand_package_name(field, reference, false);
            if (auto *error = expand_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            start = offset;
        }

        field.value.literal.append(value.literal, start, std::string::npos);

        return Result<void>::success();
    }

    Result<void> require(SourceLocation source, bool valid, std::string_view message) const
    {
        if (deferred_string(source) && !valid)
        {
            return Result<void>::failure(binding_error({source, source_file}, message));
        }

        return Result<void>::success();
    }

  private:
    Result<void> expand_package_name(Located<PackageName> &field, const VariableReference &reference,
                                     bool direct) const
    {
        auto bind_package_context_result = bind_package_context(field.value, reference, direct);
        if (auto *error = bind_package_context_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (std::move(*bind_package_context_result.value_if()))
        {
            return Result<void>::success();
        }

        if (reference.alias.empty() && file.secret_inputs.contains(reference.name) &&
            !scope.contains(reference.name) && (!globals || !globals->contains(reference.name)))
        {
            return Result<void>::failure(binding_error(
                reference.source, "cannot use secret input '" + reference.name + "' in package.name"));
        }

        auto lookup_value_result = lookup_value(file, scope, imports, globals, reference);
        if (auto *error = lookup_value_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto found_value = std::move(*lookup_value_result.value_if());
        const auto &value = *found_value;
        if (direct)
        {
            auto require_type_result = require_type(value, ValueType::String, reference.source);
            if (auto *error = require_type_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
        else
        {
            auto require_public_scalar_result = require_public_scalar(value, reference);
            if (auto *error = require_public_scalar_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }

        if (std::holds_alternative<UnboundInput>(value))
        {
            field.source.token = SourceToken::UnboundInput;
            field.value.literal += '_';
            return Result<void>::success();
        }

        return append_scalar(field.value.literal, value);
    }

    Result<VariableValue> read_value(const FieldReads::mapped_type &read) const
    {
        if (const auto *reference = std::get_if<VariableReference>(&read))
        {
            auto lookup_value_result = lookup_value(file, scope, imports, globals, *reference);
            if (auto *error = lookup_value_result.error_if())
            {
                return Result<VariableValue>::failure(std::move(*error));
            }

            const auto found = std::move(*lookup_value_result.value_if());
            return Result<VariableValue>::success(*found);
        }

        if (const auto *text = std::get_if<StringTemplate>(&read))
        {
            return bind_template(*text, file, scope, imports, globals, TemplateBinding::Resolve);
        }

        return Result<VariableValue>::failure({ErrorCode::InvalidState, "Expected a deferred field value"});
    }

    Result<bool> bind_package_context(PackageName &name, const VariableReference &reference,
                                      bool direct) const
    {
        const auto contextual =
            std::ranges::find(build_context_bindings, reference.name, &BuildContextBinding::name);
        if (reference.alias.empty() && contextual != std::end(build_context_bindings))
        {
            if (scope.contains(reference.name) || (globals && globals->contains(reference.name)) ||
                file.secret_inputs.contains(reference.name))
            {
                return Result<bool>::failure(
                    binding_error(reference.source, "ambiguous build-context variable '" + reference.name +
                                                        "' in package.name"));
            }

            if (direct && contextual->type != ValueType::String)
            {
                return Result<bool>::failure(
                    binding_error(reference.source, "package.name requires a string; interpolate '" +
                                                        reference.name + "' in a quoted template"));
            }

            name.interpolations.push_back({name.literal.size(), contextual->key, reference.source.span});
            return Result<bool>::success(true);
        }

        return Result<bool>::success(false);
    }

    const Definition &file;
    const std::string &source_file;
    const FieldReads &reads;
    const BoundImports &imports;
    const VariableScope &scope;
    const VariableScope *globals;
};

Result<void> bind_http_body(const Definition &file, HttpStore &http, const FieldReads &reads,
                            const BoundImports &imports)
{
    for (auto &[key, property] : http.body)
    {
        if (property.source.token != SourceToken::VariableReference)
        {
            continue;
        }

        const auto read = reads.find(property.source.byte);
        const auto *deferred = read == reads.end() ? nullptr : std::get_if<VariableReference>(&read->second);
        if (!deferred)
        {
            return Result<void>::failure({ErrorCode::InvalidState, "Missing deferred HTTP field"});
        }

        const auto &reference = *deferred;
        const auto context =
            std::ranges::find(build_context_bindings, reference.name, &BuildContextBinding::name);
        if (reference.alias.empty() && file.secret_inputs.contains(reference.name))
        {
            return Result<void>::failure(
                binding_error(reference.source, "Secret inputs are forbidden in HTTP bodies"));
        }

        if (reference.alias.empty() && context != std::end(build_context_bindings))
        {
            if (file.globals.contains(reference.name) || context->key == BuildContextVariable::Revision ||
                context->key == BuildContextVariable::Changelist)
            {
                return Result<void>::failure(
                    binding_error(reference.source, "Unavailable or ambiguous HTTP build context"));
            }

            property.value = context->key;
            continue;
        }

        auto lookup_value_result = lookup_value(file, file.globals, imports, nullptr, reference);
        if (auto *error = lookup_value_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto found_value = std::move(*lookup_value_result.value_if());
        const auto &value = *found_value;
        auto require_public_scalar_result = require_public_scalar(value, reference);
        if (auto *error = require_public_scalar_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        property.value = value;
    }

    return Result<void>::success();
}
} // namespace

namespace
{
Result<void> bind_step_fields(Step &step, const FieldBinder &fields)
{
    auto bind_9_result = fields.bind(step.build.role, ValueType::Role);
    if (auto *error = bind_9_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto bind_8_result = fields.bind(step.build.configuration, ValueType::Configuration);
    if (auto *error = bind_8_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto bind_7_result = fields.bind(step.build.platform, ValueType::Platform);
    if (auto *error = bind_7_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto bind_6_result = fields.bind(step.build.target, ValueType::String);
    if (auto *error = bind_6_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (step.build.target)
    {
        auto require_result =
            fields.require(step.build.target->source, build::valid_target_name(step.build.target->value),
                           "invalid build target name: expected an ASCII identifier");
        if (auto *error = require_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    auto bind_5_result = fields.bind(step.package.boot, ValueType::Scene);
    if (auto *error = bind_5_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto bind_4_result = fields.bind(step.package.content_policy, ValueType::ContentPolicy);
    if (auto *error = bind_4_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto bind_3_result = fields.bind(step.package.strict, ValueType::Boolean);
    if (auto *error = bind_3_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto bind_package_name_result = fields.bind_package_name(step.package.name);
    if (auto *error = bind_package_name_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto bind_2_result = fields.bind(step.publish_to, ValueType::Store);
    if (auto *error = bind_2_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (step.package.scenes)
    {
        for (auto &scene : step.package.scenes->value)
        {
            auto bind_result = fields.bind(scene, ValueType::Scene);
            if (auto *error = bind_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
    }

    return Result<void>::success();
}
} // namespace

Result<void> bind_definition_fields(Definition &file, const std::string &source_file, const FieldReads &reads,
                                    const BoundImports &imports)
{
    const FieldBinder entry(file, source_file, reads, imports, file.globals);
    if (deferred_string(file.engine.project_source))
    {
        Located<std::string> project{std::move(file.engine.project), file.engine.project_source};
        auto bind_6_result = entry.bind(project, ValueType::String);
        if (auto *error = bind_6_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto require_2_result =
            entry.require(project.source, !project.value.empty(), "expected a project path");
        if (auto *error = require_2_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        file.engine.project = std::move(project.value);
        file.engine.project_source = project.source;
    }

    for (auto &[name, scene] : file.engine.scenes)
    {
        auto bind_5_result = entry.bind(scene, ValueType::String);
        if (auto *error = bind_5_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    for (auto &[name, store] : file.stores)
    {
        if (store.http)
        {
            auto bind_http_body_result = bind_http_body(file, *store.http, reads, imports);
            if (auto *error = bind_http_body_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            continue;
        }

        auto bind_4_result = entry.bind(store.path, ValueType::String);
        if (auto *error = bind_4_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto require_result =
            entry.require(store.path.source, !store.path.value.empty(), "expected a nonempty store field");
        if (auto *error = require_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    for (auto &[name, environment] : file.environments)
    {
        auto bind_3_result = entry.bind(environment.parent, ValueType::Environment);
        if (auto *error = bind_3_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        for (auto &[id, requirement] : environment.requirements)
        {
            auto bind_2_result = entry.bind(requirement.version, ValueType::String);
            if (auto *error = bind_2_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
    }

    for (auto &[name, pipeline] : file.pipelines)
    {
        const FieldBinder fields(file, source_file, reads, imports, pipeline.variables, &file.globals);
        auto bind_result = fields.bind(pipeline.environment, ValueType::Environment);
        if (auto *error = bind_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        for (auto &step : pipeline.steps)
        {
            auto bind_step_fields_result = bind_step_fields(step, fields);
            if (auto *error = bind_step_fields_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
    }

    return Result<void>::success();
}
} // namespace dh::language
