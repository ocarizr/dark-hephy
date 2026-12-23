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

Result<ResourceValue> bind_resource(const Definition &file, std::string name,
                                    std::optional<ValueType> expected, const VariableSource &source)
{
    if (expected && names_resource(file, *expected, name))
    {
        return Result<ResourceValue>::success(ResourceValue{*expected, std::move(name)});
    }

    ValueType inferred = ValueType::Scene;
    std::string kinds;
    for (const auto kind : resource_kinds)
    {
        if (names_resource(file, kind, name))
        {
            kinds += kinds.empty() ? "" : ", ";
            auto type_name_4_result = type_name(kind);
            if (auto *error = type_name_4_result.error_if())
            {
                return Result<ResourceValue>::failure(std::move(*error));
            }

            kinds += std::move(*type_name_4_result.value_if());
            inferred = kind;
        }
    }

    if (expected)
    {
        auto spelling = type_name(*expected);
        if (auto *error = spelling.error_if())
        {
            return Result<ResourceValue>::failure(std::move(*error));
        }

        const std::string required(*spelling.value_if());
        if (!is_resource_type(*expected))
        {
            return Result<ResourceValue>::failure(
                binding_error(source, "expected " + required + ", got resource reference '@" + name + "'"));
        }

        const bool pipeline = file.pipelines.contains(name);
        if (kinds.empty() && !pipeline)
        {
            return Result<ResourceValue>::failure(
                binding_error(source, "unknown " + required + " '" + name + "'"));
        }

        if (pipeline)
        {
            kinds += kinds.empty() ? "pipeline" : ", pipeline";
        }

        return Result<ResourceValue>::failure(binding_error(
            source, "expected " + required + " reference, but '" + name + "' is declared as " + kinds));
    }

    if (kinds.empty())
    {
        return Result<ResourceValue>::failure(
            binding_error(source, "unknown resource reference '@" + name + "'"));
    }

    if (kinds.find(',') != std::string::npos)
    {
        return Result<ResourceValue>::failure(binding_error(source, "ambiguous resource initializer '@" +
                                                                        name + "' names " + kinds +
                                                                        "; use a typed parameter"));
    }

    return Result<ResourceValue>::success(ResourceValue{inferred, std::move(name)});
}

bool is_resource_type(ValueType type)
{
    return std::ranges::find(resource_kinds, type) != std::end(resource_kinds);
}
} // namespace dh::language
