#include "types.hpp"
#include <algorithm>
#include <cstdint>
#include <span>
#include <syntax/lexer.hpp>
#include <type_traits>
#include <utility>

namespace dh::language
{
constexpr build::BuildRole build_roles[]{build::BuildRole::Game, build::BuildRole::Editor,
                                         build::BuildRole::Client, build::BuildRole::Server,
                                         build::BuildRole::Program};
constexpr build::BuildConfiguration build_configurations[]{
    build::BuildConfiguration::Debug, build::BuildConfiguration::DebugGame,
    build::BuildConfiguration::Development, build::BuildConfiguration::Test,
    build::BuildConfiguration::Shipping};
constexpr build::TargetPlatform build_platforms[]{build::TargetPlatform::Windows,
                                                  build::TargetPlatform::Linux, build::TargetPlatform::MacOS};

struct ParameterType
{
    ValueType field;
    std::string_view spelling;
};

constexpr ParameterType value_types[]{{ValueType::String, "string"},
                                      {ValueType::Boolean, "boolean"},
                                      {ValueType::Integer, "integer"},
                                      {ValueType::Role, "role"},
                                      {ValueType::Configuration, "configuration"},
                                      {ValueType::Platform, "platform"},
                                      {ValueType::Store, "store"},
                                      {ValueType::Environment, "environment"},
                                      {ValueType::Scene, "scene"},
                                      {ValueType::ContentPolicy, content::policy_keyword}};

Result<std::string_view> type_name(ValueType type)
{
    const auto found = std::ranges::find(value_types, type, &ParameterType::field);
    if (found == std::end(value_types))
    {
        return Result<std::string_view>::failure({ErrorCode::InvalidState, "Unknown parameter type"});
    }

    return Result<std::string_view>::success(found->spelling);
}

template <typename Value>
Result<std::optional<Value>> enum_member(std::span<const Value> members, std::string_view spelling,
                                         Result<std::string_view> (*name)(Value))
{
    for (const auto member : members)
    {
        auto member_name = name(member);
        if (auto *error = member_name.error_if())
        {
            return Result<std::optional<Value>>::failure(std::move(*error));
        }

        if (*member_name.value_if() == spelling)
        {
            return Result<std::optional<Value>>::success(member);
        }
    }

    return Result<std::optional<Value>>::success(std::nullopt);
}

Result<std::optional<VariableValue>> typed_enum(ValueType type, std::string_view spelling)
{
    switch (type)
    {
    case ValueType::Role: {
        auto match = enum_member<build::BuildRole>(build_roles, spelling, build::role_name);
        if (auto *error = match.error_if())
        {
            return Result<std::optional<VariableValue>>::failure(std::move(*error));
        }

        return Result<std::optional<VariableValue>>::success(*match.value_if());
    }
    case ValueType::Configuration: {
        auto match =
            enum_member<build::BuildConfiguration>(build_configurations, spelling, build::configuration_name);
        if (auto *error = match.error_if())
        {
            return Result<std::optional<VariableValue>>::failure(std::move(*error));
        }

        return Result<std::optional<VariableValue>>::success(*match.value_if());
    }
    case ValueType::Platform: {
        auto match = enum_member<build::TargetPlatform>(build_platforms, spelling, build::platform_name);
        if (auto *error = match.error_if())
        {
            return Result<std::optional<VariableValue>>::failure(std::move(*error));
        }

        return Result<std::optional<VariableValue>>::success(*match.value_if());
    }
    default:
        return Result<std::optional<VariableValue>>::success(std::optional<VariableValue>{});
    }
}

ValueType value_type(const VariableValue &value)
{
    return std::visit(
        []<typename T>(const T &item) {
            if constexpr (std::is_same_v<T, std::string>)
            {
                return ValueType::String;
            }
            else if constexpr (std::is_same_v<T, bool>)
            {
                return ValueType::Boolean;
            }
            else if constexpr (std::is_same_v<T, std::int64_t>)
            {
                return ValueType::Integer;
            }
            else if constexpr (std::is_same_v<T, build::BuildRole>)
            {
                return ValueType::Role;
            }
            else if constexpr (std::is_same_v<T, build::BuildConfiguration>)
            {
                return ValueType::Configuration;
            }
            else if constexpr (std::is_same_v<T, build::TargetPlatform>)
            {
                return ValueType::Platform;
            }
            else if constexpr (std::is_same_v<T, UnboundInput>)
            {
                return item.type;
            }
            else
            {
                return item.kind;
            }
        },
        value);
}

VariableValue lower_scalar(ScalarLiteral value)
{
    return std::visit([](auto &&literal) -> VariableValue { return std::move(literal); }, std::move(value));
}

std::optional<ValueType> parameter_type(std::string_view spelling)
{
    const auto match = std::ranges::find(value_types, spelling, &ParameterType::spelling);
    return match == std::end(value_types) ? std::nullopt : std::optional{match->field};
}

std::optional<SecretProvider> secret_provider(std::string_view name)
{
    if (name == azure_key_vault_provider)
    {
        return SecretProvider::AzureKeyVault;
    }

    if (name == aws_secrets_manager_provider)
    {
        return SecretProvider::AwsSecretsManager;
    }

    return std::nullopt;
}

namespace
{
Error initializer_error(std::string_view file, std::string_view message, SourceLocation source)
{
    return {ErrorCode::InvalidInput, syntax::variable_diagnostic({source, std::string(file)}, message)};
}

Result<VariableValue> enum_initializer(std::string_view file, std::string_view spelling,
                                       std::optional<ValueType> expected, SourceLocation source)
{
    if (expected)
    {
        auto typed_enum_result = typed_enum(*expected, spelling);
        if (auto *error = typed_enum_result.error_if())
        {
            return Result<VariableValue>::failure(std::move(*error));
        }

        if (auto value = std::move(*typed_enum_result.value_if()))
        {
            return Result<VariableValue>::success(std::move(*value));
        }

        auto type_name_result = type_name(*expected);
        if (auto *error = type_name_result.error_if())
        {
            return Result<VariableValue>::failure(std::move(*error));
        }

        return Result<VariableValue>::failure(
            initializer_error(file,
                              "expected " + std::string(*type_name_result.value_if()) +
                                  ", got bare identifier '" + std::string(spelling) + "'",
                              source));
    }

    auto role_match = enum_member<build::BuildRole>(build_roles, spelling, build::role_name);
    if (auto *error = role_match.error_if())
    {
        return Result<VariableValue>::failure(std::move(*error));
    }

    auto configuration_match =
        enum_member<build::BuildConfiguration>(build_configurations, spelling, build::configuration_name);
    if (auto *error = configuration_match.error_if())
    {
        return Result<VariableValue>::failure(std::move(*error));
    }

    auto platform_match = enum_member<build::TargetPlatform>(build_platforms, spelling, build::platform_name);
    if (auto *error = platform_match.error_if())
    {
        return Result<VariableValue>::failure(std::move(*error));
    }

    const auto &role = *role_match.value_if();
    const auto &configuration = *configuration_match.value_if();
    const auto &platform = *platform_match.value_if();
    if ((role.has_value() + configuration.has_value() + platform.has_value()) > 1)
    {
        return Result<VariableValue>::failure(initializer_error(
            file, "ambiguous enum initializer '" + std::string(spelling) + "'; use a typed parameter",
            source));
    }

    if (role)
    {
        return Result<VariableValue>::success(*role);
    }

    if (configuration)
    {
        return Result<VariableValue>::success(*configuration);
    }

    if (platform)
    {
        return Result<VariableValue>::success(*platform);
    }

    return Result<VariableValue>::failure(
        initializer_error(file, "unknown enum initializer '" + std::string(spelling) + "'", source));
}

} // namespace

Result<void> set_initializer(Variable &variable, Located<Initializer> initializer, std::string_view file)
{
    if (auto *reference = std::get_if<VariableReference>(&initializer.value))
    {
        variable.reference = std::move(*reference);
        return Result<void>::success();
    }

    if (auto *value = std::get_if<StringTemplate>(&initializer.value))
    {
        if (variable.declared_type && *variable.declared_type != ValueType::String)
        {
            auto type_name_3_result = type_name(*variable.declared_type);
            if (auto *error = type_name_3_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            return Result<void>::failure(initializer_error(
                file, "expected " + std::string(*type_name_3_result.value_if()) + ", got string",
                initializer.source));
        }

        variable.string_template = std::move(*value);
        return Result<void>::success();
    }

    if (auto *resource = std::get_if<Located<std::string>>(&initializer.value))
    {
        variable.resource_literal = std::move(*resource);
        return Result<void>::success();
    }

    if (const auto *bare = std::get_if<BareInitializer>(&initializer.value))
    {
        auto enum_initializer_result =
            enum_initializer(file, bare->spelling, variable.declared_type, initializer.source);
        if (auto *error = enum_initializer_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        variable.value = std::move(*enum_initializer_result.value_if());
        return Result<void>::success();
    }

    auto *scalar = std::get_if<ScalarLiteral>(&initializer.value);
    if (!scalar)
    {
        return Result<void>::failure({ErrorCode::InvalidState, "Expected a scalar initializer"});
    }

    auto value = lower_scalar(std::move(*scalar));
    if (variable.declared_type && value_type(value) != *variable.declared_type)
    {
        auto type_name_2_result = type_name(*variable.declared_type);
        if (auto *error = type_name_2_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto type_name_result = type_name(value_type(value));
        if (auto *error = type_name_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        return Result<void>::failure(
            initializer_error(file,
                              "expected " + std::string(*type_name_2_result.value_if()) + ", got " +
                                  std::string(*type_name_result.value_if()),
                              initializer.source));
    }

    variable.value = std::move(value);

    return Result<void>::success();
}

Error binding_error(const VariableSource &source, std::string_view message)
{
    return {ErrorCode::InvalidInput, syntax::variable_diagnostic(source, message)};
}

Result<void> require_type(const VariableValue &value, ValueType expected, const VariableSource &source)
{
    const auto actual = value_type(value);
    if (actual != expected)
    {
        auto type_name_2_result = type_name(expected);
        if (auto *error = type_name_2_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto type_name_result = type_name(actual);
        if (auto *error = type_name_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto message = "expected " + std::string(std::move(*type_name_2_result.value_if())) + ", got " +
                       std::string(std::move(*type_name_result.value_if()));
        if (const auto *resource = std::get_if<ResourceValue>(&value))
        {
            message += " reference '@" + resource->name + "'";
        }

        return Result<void>::failure(binding_error(source, message));
    }

    return Result<void>::success();
}
} // namespace dh::language
