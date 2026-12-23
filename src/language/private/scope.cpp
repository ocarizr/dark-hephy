#include "binding_context.hpp"
#include <algorithm>
#include <set>
#include <syntax/lexer.hpp>
#include <utility>

namespace dh::language
{
namespace
{
Result<const VariableValue *> external_value(const VariableReference &reference, const BoundImports &imports,
                                             const VariableScope *globals)
{
    const VariableScope *outer = globals;
    if (!reference.alias.empty())
    {
        const auto imported = imports.find(reference.alias);
        if (imported == imports.end())
        {
            return Result<const VariableValue *>::failure(
                {ErrorCode::InvalidInput,
                 syntax::variable_diagnostic(reference.source,
                                             "unknown module alias '" + reference.alias + "'")});
        }

        outer = imported->second;
    }

    if (outer)
    {
        const auto found = outer->find(reference.name);
        if (found != outer->end())
        {
            if (!reference.alias.empty() && !found->second.exported)
            {
                return Result<const VariableValue *>::failure(
                    {ErrorCode::InvalidInput,
                     syntax::variable_diagnostic(reference.source, "variable '" + reference.name +
                                                                       "' is private in module '" +
                                                                       reference.alias + "'")});
            }

            if (!found->second.value)
            {
                return Result<const VariableValue *>::failure(
                    {ErrorCode::InvalidState, "Expected a bound external variable"});
            }

            return Result<const VariableValue *>::success(&*found->second.value);
        }
    }

    const auto qualifier = reference.alias.empty() ? "" : " in module '" + reference.alias + "'";
    return Result<const VariableValue *>::failure(
        {ErrorCode::InvalidInput,
         syntax::variable_diagnostic(reference.source,
                                     "unknown variable '" + reference.name + "'" + qualifier)});
}
} // namespace

Result<const VariableValue *> lookup_value(const Definition &file, const VariableScope &scope,
                                           const BoundImports &imports, const VariableScope *globals,
                                           const VariableReference &reference)
{
    if (reference.alias.empty())
    {
        if (const auto local = scope.find(reference.name); local != scope.end())
        {
            if (!local->second.value)
            {
                return Result<const VariableValue *>::failure(
                    {ErrorCode::InvalidState, "Expected a bound local variable"});
            }

            return Result<const VariableValue *>::success(&*local->second.value);
        }

        if (reference.source.span.token == SourceToken::StringTemplate &&
            (!globals || !globals->contains(reference.name)) && file.secret_inputs.contains(reference.name))
        {
            return Result<const VariableValue *>::failure(
                binding_error(reference.source, "cannot interpolate secret input '" + reference.name + "'"));
        }
    }

    return external_value(reference, imports, globals);
}

namespace
{
struct Frame
{
    VariableScope::iterator binding;
    size_t next_dependency = 0;
};

Result<void> visit_dependency(const std::vector<Frame> &chain, std::set<const Variable *> &visiting,
                              VariableScope::iterator target, const VariableReference &reference)
{
    if (!visiting.insert(&target->second).second)
    {
        std::string cycle;
        for (auto link = std::ranges::find(chain, target, &Frame::binding); link != chain.end(); ++link)
        {
            cycle += link->binding->first + " -> ";
        }

        return Result<void>::failure(
            binding_error(reference.source, "cyclic variable binding: " + cycle + target->first));
    }

    return Result<void>::success();
}

Result<void> bind_initializer(Variable &variable, const Definition &file, const VariableScope &scope,
                              const BoundImports &imports, const VariableScope *globals, TemplateBinding mode)
{
    if (variable.string_template)
    {
        auto expanded = bind_template(*variable.string_template, file, scope, imports, globals, mode);
        if (auto *error = expanded.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        variable.value = std::move(*expanded.value_if());
        return Result<void>::success();
    }

    if (!variable.reference)
    {
        return Result<void>::failure(
            {ErrorCode::InvalidState, "Expected an initializer or a bound variable"});
    }

    const auto &reference = *variable.reference;
    auto found = lookup_value(file, scope, imports, globals, reference);
    if (auto *error = found.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &value = **found.value_if();
    if (const auto expected = variable.declared_type)
    {
        auto checked = require_type(value, *expected, reference.source);
        if (!checked)
        {
            return checked;
        }
    }

    variable.value = value;
    return Result<void>::success();
}
} // namespace

Result<void> bind_variables(const Definition &file, VariableScope &scope, const BoundImports &imports,
                            const VariableScope *globals, TemplateBinding mode)
{
    for (auto &[name, variable] : scope)
    {
        if (variable.resource_literal)
        {
            auto &literal = *variable.resource_literal;
            auto bind_resource_result = bind_resource(file, std::move(literal.value), variable.declared_type,
                                                      {literal.source, variable.source.file});
            if (auto *error = bind_resource_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            variable.value = std::move(*bind_resource_result.value_if());
            variable.resource_literal.reset();
        }
    }

    const auto dependency = [](const Variable &variable, size_t index) -> const VariableReference * {
        if (variable.string_template && index < variable.string_template->interpolations.size())
        {
            return &variable.string_template->interpolations[index].reference;
        }

        return index == 0 && variable.reference ? &*variable.reference : nullptr;
    };

    std::vector<Frame> chain;
    std::set<const Variable *> visiting;
    for (auto current = scope.begin(); current != scope.end(); ++current)
    {
        if (current->second.value)
        {
            continue;
        }

        chain.push_back({current});
        visiting.insert(&current->second);
        while (!chain.empty())
        {
            auto &frame = chain.back();
            auto &variable = frame.binding->second;
            if (const auto *reference = dependency(variable, frame.next_dependency++))
            {
                const auto target = reference->alias.empty() ? scope.find(reference->name) : scope.end();
                if (target == scope.end() || target->second.value)
                {
                    continue;
                }

                auto visit_dependency_result = visit_dependency(chain, visiting, target, *reference);
                if (auto *error = visit_dependency_result.error_if())
                {
                    return Result<void>::failure(std::move(*error));
                }

                chain.push_back({target});
                continue;
            }

            auto bound = bind_initializer(variable, file, scope, imports, globals, mode);
            if (!bound)
            {
                return bound;
            }

            visiting.erase(&variable);
            chain.pop_back();
        }
    }

    return Result<void>::success();
}
} // namespace dh::language
