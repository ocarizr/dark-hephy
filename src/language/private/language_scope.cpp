#include "language_binding.hpp"
#include <algorithm>
#include <darkhephy/syntax/lexer.hpp>
#include <set>
#include <stdexcept>
#include <utility>

namespace dh::language
{
namespace
{
const VariableValue &external_value(const VariableReference &reference, const BoundImports &imports,
                                    const VariableScope *globals)
{
    const VariableScope *outer = globals;
    if (!reference.alias.empty())
    {
        const auto imported = imports.find(reference.alias);
        if (imported == imports.end())
        {
            throw std::invalid_argument(syntax::variable_diagnostic(
                reference.source, "unknown module alias '" + reference.alias + "'"));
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
                throw std::invalid_argument(syntax::variable_diagnostic(
                    reference.source,
                    "variable '" + reference.name + "' is private in module '" + reference.alias + "'"));
            }

            return *found->second.value;
        }
    }

    const auto qualifier = reference.alias.empty() ? "" : " in module '" + reference.alias + "'";
    throw std::invalid_argument(syntax::variable_diagnostic(
        reference.source, "unknown variable '" + reference.name + "'" + qualifier));
}
} // namespace

const VariableValue &lookup_value(const Definition &file, const VariableScope &scope,
                                  const BoundImports &imports, const VariableScope *globals,
                                  const VariableReference &reference)
{
    if (reference.alias.empty())
    {
        if (const auto local = scope.find(reference.name); local != scope.end())
        {
            return *local->second.value;
        }

        if (reference.source.span.token == SourceToken::StringTemplate &&
            (!globals || !globals->contains(reference.name)) && file.secret_inputs.contains(reference.name))
        {
            binding_error(reference.source, "cannot interpolate secret input '" + reference.name + "'");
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

void visit_dependency(const std::vector<Frame> &chain, std::set<const Variable *> &visiting,
                      VariableScope::iterator target, const VariableReference &reference)
{
    if (!visiting.insert(&target->second).second)
    {
        std::string cycle;
        for (auto link = std::ranges::find(chain, target, &Frame::binding); link != chain.end(); ++link)
        {
            cycle += link->binding->first + " -> ";
        }

        binding_error(reference.source, "cyclic variable binding: " + cycle + target->first);
    }
}
} // namespace

void bind_variables(const Definition &file, VariableScope &scope, const BoundImports &imports,
                    const VariableScope *globals, TemplateBinding mode)
{
    for (auto &[name, variable] : scope)
    {
        if (variable.resource_literal)
        {
            auto &literal = *variable.resource_literal;
            variable.value = bind_resource(file, std::move(literal.value), variable.declared_type,
                                           {literal.source, variable.source.file});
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

                visit_dependency(chain, visiting, target, *reference);
                chain.push_back({target});
                continue;
            }

            if (variable.string_template)
            {
                variable.value =
                    bind_template(*variable.string_template, file, scope, imports, globals, mode);
            }
            else
            {
                const auto &reference = *variable.reference;
                const auto &value = lookup_value(file, scope, imports, globals, reference);
                if (const auto expected = variable.declared_type)
                {
                    require_type(value, *expected, reference.source);
                }

                variable.value = value;
            }

            visiting.erase(&variable);
            chain.pop_back();
        }
    }
}
} // namespace dh::language
