#include "language_types.hpp"
#include <algorithm>
#include <cstdint>
#include <darkhephy/syntax/lexer.hpp>
#include <span>
#include <stdexcept>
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

std::string_view type_name(ValueType type)
{
    return std::ranges::find(value_types, type, &ParameterType::field)->spelling;
}

template <typename Value>
std::optional<Value> enum_member(std::span<const Value> members, std::string_view spelling,
                                 std::string_view (*name)(Value))
{
    const auto match = std::ranges::find(members, spelling, name);
    return match == members.end() ? std::nullopt : std::optional{*match};
}

std::optional<VariableValue> typed_enum(ValueType type, std::string_view spelling)
{
    switch (type)
    {
    case ValueType::Role:
        return enum_member<build::BuildRole>(build_roles, spelling, build::role_name);
    case ValueType::Configuration:
        return enum_member<build::BuildConfiguration>(build_configurations, spelling,
                                                      build::configuration_name);
    case ValueType::Platform:
        return enum_member<build::TargetPlatform>(build_platforms, spelling, build::platform_name);
    default:
        return {};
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
[[noreturn]] void initializer_error(std::string_view file, std::string_view message, SourceLocation source)
{
    throw std::invalid_argument(syntax::variable_diagnostic({source, std::string(file)}, message));
}

VariableValue enum_initializer(std::string_view file, std::string_view spelling,
                               std::optional<ValueType> expected, SourceLocation source)
{
    if (expected)
    {
        if (auto value = typed_enum(*expected, spelling))
        {
            return std::move(*value);
        }

        initializer_error(file,
                          "expected " + std::string(type_name(*expected)) + ", got bare identifier '" +
                              std::string(spelling) + "'",
                          source);
    }

    const auto role = enum_member<build::BuildRole>(build_roles, spelling, build::role_name);
    const auto configuration =
        enum_member<build::BuildConfiguration>(build_configurations, spelling, build::configuration_name);
    const auto platform = enum_member<build::TargetPlatform>(build_platforms, spelling, build::platform_name);
    if ((role.has_value() + configuration.has_value() + platform.has_value()) > 1)
    {
        initializer_error(file,
                          "ambiguous enum initializer '" + std::string(spelling) + "'; use a typed parameter",
                          source);
    }

    if (role)
    {
        return *role;
    }

    if (configuration)
    {
        return *configuration;
    }

    if (platform)
    {
        return *platform;
    }

    initializer_error(file, "unknown enum initializer '" + std::string(spelling) + "'", source);
}

} // namespace

void set_initializer(Variable &variable, Located<Initializer> initializer, std::string_view file)
{
    if (auto *reference = std::get_if<VariableReference>(&initializer.value))
    {
        variable.reference = std::move(*reference);
        return;
    }

    if (auto *value = std::get_if<StringTemplate>(&initializer.value))
    {
        if (variable.declared_type && *variable.declared_type != ValueType::String)
        {
            initializer_error(file,
                              "expected " + std::string(type_name(*variable.declared_type)) + ", got string",
                              initializer.source);
        }

        variable.string_template = std::move(*value);
        return;
    }

    if (auto *resource = std::get_if<Located<std::string>>(&initializer.value))
    {
        variable.resource_literal = std::move(*resource);
        return;
    }

    if (const auto *bare = std::get_if<BareInitializer>(&initializer.value))
    {
        variable.value = enum_initializer(file, bare->spelling, variable.declared_type, initializer.source);
        return;
    }

    auto value = lower_scalar(std::get<ScalarLiteral>(std::move(initializer.value)));
    if (variable.declared_type && value_type(value) != *variable.declared_type)
    {
        initializer_error(file,
                          "expected " + std::string(type_name(*variable.declared_type)) + ", got " +
                              std::string(type_name(value_type(value))),
                          initializer.source);
    }

    variable.value = std::move(value);
}

[[noreturn]] void binding_error(const VariableSource &source, std::string_view message)
{
    throw std::invalid_argument(syntax::variable_diagnostic(source, message));
}

void require_type(const VariableValue &value, ValueType expected, const VariableSource &source)
{
    const auto actual = value_type(value);
    if (actual != expected)
    {
        auto message =
            "expected " + std::string(type_name(expected)) + ", got " + std::string(type_name(actual));
        if (const auto *resource = std::get_if<ResourceValue>(&value))
        {
            message += " reference '@" + resource->name + "'";
        }

        binding_error(source, message);
    }
}
} // namespace dh::language
