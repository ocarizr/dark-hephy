#pragma once

#include <artifacts/models/products.hpp>
#include <artifacts/publication_compatibility.hpp>
#include <language/definition_binding.hpp>
#include <result/result.hpp>
#include <workflow/planning.hpp>

namespace dh::production
{
inline Result<std::string> http_public_value(const VariableValue &property)
{
    return std::visit(
        []<typename T>(const T &value) -> Result<std::string> {
            if constexpr (std::is_same_v<T, std::string>)
            {
                return Result<std::string>::success(artifacts::json_string(value));
            }
            else if constexpr (std::is_same_v<T, bool>)
            {
                return Result<std::string>::success(value ? "true" : "false");
            }
            else if constexpr (std::is_same_v<T, std::int64_t>)
            {
                return Result<std::string>::success(std::to_string(value));
            }
            else if constexpr (std::is_same_v<T, build::BuildRole> ||
                               std::is_same_v<T, build::BuildConfiguration> ||
                               std::is_same_v<T, build::TargetPlatform>)
            {
                const auto name = [&] {
                    if constexpr (std::is_same_v<T, build::BuildRole>)
                    {
                        return build::role_name(value);
                    }
                    else if constexpr (std::is_same_v<T, build::BuildConfiguration>)
                    {
                        return build::configuration_name(value);
                    }
                    else
                    {
                        return build::platform_name(value);
                    }
                }();
                if (const auto *error = name.error_if())
                {
                    return Result<std::string>::failure(*error);
                }

                return Result<std::string>::success(artifacts::json_string(*name.value_if()));
            }
            else
            {
                return Result<std::string>::failure(
                    {ErrorCode::InvalidState, "HTTP body contains an unresolved public value"});
            }
        },
        property);
}

inline Result<std::string> http_context_value(BuildContextVariable variable,
                                              const artifacts::Manifest &manifest, PackageNamingRules naming)
{
    if (!manifest.origin.build || !manifest.origin.project)
    {
        return Result<std::string>::failure(
            {ErrorCode::InvalidState, "Verified package is missing HTTP build context"});
    }

    const auto &identity = *manifest.origin.build;
    const PackageNamingEvidence context{.engine_version = identity.engine_build,
                                        .engine_display_name = naming.display_name};
    auto resolved = build_context_value(variable, *manifest.origin.project, identity, context);
    if (auto *error = resolved.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    const auto &value = *resolved.value_if();
    if (!value || value->empty())
    {
        return Result<std::string>::failure(
            {ErrorCode::Unavailable, "Verified package is missing HTTP build context"});
    }

    return Result<std::string>::success(artifacts::json_string(*value));
}

inline Result<std::string> http_property_json(const HttpBody::mapped_type &property,
                                              const artifacts::Manifest &manifest, PackageNamingRules naming)
{
    if (const auto *variable = std::get_if<BuildContextVariable>(&property.value))
    {
        return http_context_value(*variable, manifest, naming);
    }

    if (const auto *public_value = std::get_if<VariableValue>(&property.value))
    {
        return http_public_value(*public_value);
    }

    return Result<std::string>::failure(
        {ErrorCode::InvalidState, "HTTP body contains an unresolved public value"});
}

inline Result<std::string> http_metadata(const HttpBody &body, const artifacts::Manifest &manifest,
                                         PackageNamingRules naming = {})
{
    std::string result = "{";
    for (const auto &[key, property] : body)
    {
        if (result.size() > 1)
        {
            result += ',';
        }

        result += artifacts::json_string(key) + ':';
        auto value = http_property_json(property, manifest, naming);
        if (auto *error = value.error_if())
        {
            return Result<std::string>::failure(std::move(*error));
        }

        result += *value.value_if();
    }

    return Result<std::string>::success(result + '}');
}

} // namespace dh::production
