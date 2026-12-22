#include "binding_context.hpp"
#include <algorithm>
#include <environment/requirements_and_recipes.hpp>
#include <utility>

namespace dh::language
{
constexpr ValueType resource_kinds[]{ValueType::Scene, ValueType::Store, ValueType::Environment,
                                     ValueType::ContentPolicy};

bool names_resource(const Definition &file, ValueType kind, std::string_view name)
{
    switch (kind)
    {
    case ValueType::Scene:
        return file.engine.scenes.contains(name);
    case ValueType::ContentPolicy:
        return file.content_policies.contains(name);
    case ValueType::Store:
        return file.stores.contains(name);
    case ValueType::Environment:
        return name == environment::engine_default_recipe || file.environments.contains(name);
    default:
        return false;
    }
}

ResourceValue bind_resource(const Definition &file, std::string name, std::optional<ValueType> expected,
                            const VariableSource &source)
{
    if (expected && names_resource(file, *expected, name))
    {
        return {*expected, std::move(name)};
    }

    ValueType inferred = ValueType::Scene;
    std::string kinds;
    for (const auto kind : resource_kinds)
    {
        if (names_resource(file, kind, name))
        {
            kinds += kinds.empty() ? "" : ", ";
            kinds += type_name(kind);
            inferred = kind;
        }
    }

    if (expected)
    {
        if (std::ranges::find(resource_kinds, *expected) == std::end(resource_kinds))
        {
            binding_error(source, "expected " + std::string(type_name(*expected)) +
                                      ", got resource reference '@" + name + "'");
        }

        if (kinds.empty() && !file.pipelines.contains(name))
        {
            binding_error(source, "unknown " + std::string(type_name(*expected)) + " '" + name + "'");
        }

        if (file.pipelines.contains(name))
        {
            kinds += kinds.empty() ? "pipeline" : ", pipeline";
        }

        binding_error(source, "expected " + std::string(type_name(*expected)) + " reference, but '" + name +
                                  "' is declared as " + kinds);
    }

    if (kinds.empty())
    {
        binding_error(source, "unknown resource reference '@" + name + "'");
    }

    if (kinds.find(',') != std::string::npos)
    {
        binding_error(source, "ambiguous resource initializer '@" + name + "' names " + kinds +
                                  "; use a typed parameter");
    }

    return {inferred, std::move(name)};
}

bool is_resource_type(ValueType type)
{
    return std::ranges::find(resource_kinds, type) != std::end(resource_kinds);
}
} // namespace dh::language
