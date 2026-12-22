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

    template <typename T> void bind(std::optional<Located<T>> &field, ValueType expected) const
    {
        if (field)
        {
            bind(*field, expected);
        }
    }

    template <typename T> void bind(Located<T> &field, ValueType expected) const
    {
        if (!deferred_string(field.source))
        {
            return;
        }

        const auto &read = reads.at(field.source.byte);
        const auto *reference = std::get_if<VariableReference>(&read);
        const auto source = reference ? reference->source : VariableSource{field.source, source_file};
        std::optional<VariableValue> expanded;
        if (!reference)
        {
            expanded = bind_template(std::get<StringTemplate>(read), file, scope, imports, globals,
                                     TemplateBinding::Resolve);
        }

        const auto &value = reference ? lookup_value(file, scope, imports, globals, *reference) : *expanded;
        require_type(value, expected, source);
        if (std::holds_alternative<UnboundInput>(value))
        {
            field.source.token = SourceToken::UnboundInput;
            return;
        }

        if constexpr (std::is_same_v<T, environment::RecipeId> || std::is_same_v<T, content::PolicyId> ||
                      std::is_same_v<T, SceneId>)
        {
            field.value = {std::get<ResourceValue>(value).name};
        }
        else if constexpr (std::is_same_v<T, environment::Version>)
        {
            const auto version = environment::parse_version(std::get<std::string>(value));
            if (!version)
            {
                binding_error(source,
                              "expected a version with one to four unsigned 32-bit decimal components");
            }

            field.value = *version;
        }
        else if constexpr (std::is_same_v<T, std::string>)
        {
            field.value = expected == ValueType::String ? std::get<std::string>(value)
                                                        : std::get<ResourceValue>(value).name;
        }
        else
        {
            field.value = std::get<T>(value);
        }
    }

    void bind_package_name(std::optional<Located<PackageName>> &name) const
    {
        if (!name || !deferred_string(name->source))
        {
            return;
        }

        auto &field = *name;
        const auto expand = [&](const VariableReference &reference, bool direct) {
            if (bind_package_context(field.value, reference, direct))
            {
                return;
            }

            if (reference.alias.empty() && file.secret_inputs.contains(reference.name) &&
                !scope.contains(reference.name) && (!globals || !globals->contains(reference.name)))
            {
                binding_error(reference.source,
                              "cannot use secret input '" + reference.name + "' in package.name");
            }

            const auto &value = lookup_value(file, scope, imports, globals, reference);
            if (direct)
            {
                require_type(value, ValueType::String, reference.source);
            }
            else
            {
                require_public_scalar(value, reference);
            }

            if (std::holds_alternative<UnboundInput>(value))
            {
                field.source.token = SourceToken::UnboundInput;
                field.value.literal += '_';
                return;
            }

            append_scalar(field.value.literal, value);
        };

        const auto &read = reads.at(field.source.byte);
        if (const auto *reference = std::get_if<VariableReference>(&read))
        {
            expand(*reference, true);
            return;
        }

        const auto &value = std::get<StringTemplate>(read);
        size_t start = 0;
        for (const auto &[offset, reference] : value.interpolations)
        {
            field.value.literal.append(value.literal, start, offset - start);
            expand(reference, false);
            start = offset;
        }

        field.value.literal.append(value.literal, start, std::string::npos);
    }

    void require(SourceLocation source, bool valid, std::string_view message) const
    {
        if (deferred_string(source) && !valid)
        {
            binding_error({source, source_file}, message);
        }
    }

  private:
    bool bind_package_context(PackageName &name, const VariableReference &reference, bool direct) const
    {
        const auto contextual =
            std::ranges::find(build_context_bindings, reference.name, &BuildContextBinding::name);
        if (reference.alias.empty() && contextual != std::end(build_context_bindings))
        {
            if (scope.contains(reference.name) || (globals && globals->contains(reference.name)) ||
                file.secret_inputs.contains(reference.name))
            {
                binding_error(reference.source,
                              "ambiguous build-context variable '" + reference.name + "' in package.name");
            }

            if (direct && contextual->type != ValueType::String)
            {
                binding_error(reference.source, "package.name requires a string; interpolate '" +
                                                    reference.name + "' in a quoted template");
            }

            name.interpolations.push_back({name.literal.size(), contextual->key, reference.source.span});
            return true;
        }

        return false;
    }

    const Definition &file;
    const std::string &source_file;
    const FieldReads &reads;
    const BoundImports &imports;
    const VariableScope &scope;
    const VariableScope *globals;
};

void bind_http_body(const Definition &file, HttpStore &http, const FieldReads &reads,
                    const BoundImports &imports)
{
    for (auto &[key, property] : http.body)
    {
        if (property.source.token != SourceToken::VariableReference)
        {
            continue;
        }

        const auto &reference = std::get<VariableReference>(reads.at(property.source.byte));
        const auto context =
            std::ranges::find(build_context_bindings, reference.name, &BuildContextBinding::name);
        if (reference.alias.empty() && file.secret_inputs.contains(reference.name))
        {
            binding_error(reference.source, "Secret inputs are forbidden in HTTP bodies");
        }

        if (reference.alias.empty() && context != std::end(build_context_bindings))
        {
            if (file.globals.contains(reference.name) || context->key == BuildContextVariable::Revision ||
                context->key == BuildContextVariable::Changelist)
            {
                binding_error(reference.source, "Unavailable or ambiguous HTTP build context");
            }

            property.value = context->key;
            continue;
        }

        const auto &value = lookup_value(file, file.globals, imports, nullptr, reference);
        require_public_scalar(value, reference);
        property.value = value;
    }
}
} // namespace

void bind_definition_fields(Definition &file, const std::string &source_file, const FieldReads &reads,
                            const BoundImports &imports)
{
    const FieldBinder entry(file, source_file, reads, imports, file.globals);
    if (deferred_string(file.engine.project_source))
    {
        Located<std::string> project{std::move(file.engine.project), file.engine.project_source};
        entry.bind(project, ValueType::String);
        entry.require(project.source, !project.value.empty(), "expected a project path");
        file.engine.project = std::move(project.value);
        file.engine.project_source = project.source;
    }

    for (auto &[name, scene] : file.engine.scenes)
    {
        entry.bind(scene, ValueType::String);
    }

    for (auto &[name, store] : file.stores)
    {
        if (store.http)
        {
            bind_http_body(file, *store.http, reads, imports);
            continue;
        }

        entry.bind(store.path, ValueType::String);
        entry.require(store.path.source, !store.path.value.empty(), "expected a nonempty store field");
    }

    for (auto &[name, environment] : file.environments)
    {
        entry.bind(environment.parent, ValueType::Environment);
        for (auto &[id, requirement] : environment.requirements)
        {
            entry.bind(requirement.version, ValueType::String);
        }
    }

    for (auto &[name, pipeline] : file.pipelines)
    {
        const FieldBinder fields(file, source_file, reads, imports, pipeline.variables, &file.globals);
        fields.bind(pipeline.environment, ValueType::Environment);
        for (auto &step : pipeline.steps)
        {
            fields.bind(step.build.role, ValueType::Role);
            fields.bind(step.build.configuration, ValueType::Configuration);
            fields.bind(step.build.platform, ValueType::Platform);
            fields.bind(step.build.target, ValueType::String);
            if (step.build.target)
            {
                fields.require(step.build.target->source, build::valid_target_name(step.build.target->value),
                               "invalid build target name: expected an ASCII identifier");
            }

            fields.bind(step.package.boot, ValueType::Scene);
            fields.bind(step.package.content_policy, ValueType::ContentPolicy);
            fields.bind(step.package.strict, ValueType::Boolean);
            fields.bind_package_name(step.package.name);
            fields.bind(step.publish_to, ValueType::Store);
            if (step.package.scenes)
            {
                for (auto &scene : step.package.scenes->value)
                {
                    fields.bind(scene, ValueType::Scene);
                }
            }
        }
    }
}
} // namespace dh::language
