#include "language.hpp"
#include "environment.hpp"
#include "language_entry.hpp"
#include "paths.hpp"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <darkhephy/syntax/grammar.hpp>
#include <deque>
#include <fstream>
#include <set>
#include <span>
#include <sstream>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace dh::syntax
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

constexpr std::string_view provider_field = "provider";

bool deferred_string(SourceLocation source)
{
    return source.token == SourceToken::VariableReference || source.token == SourceToken::StringTemplate;
}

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
    throw std::invalid_argument(variable_diagnostic({source, std::string(file)}, message));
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

class Reader : public Lexer
{
  public:
    using Lexer::Lexer;

    HostProfile profile()
    {
        HostProfile result;
        const auto fields = json_object([&](const std::string &key) {
            if (key == "schema")
            {
                expect("1");
            }
            else if (key == "effects")
            {
                expect("[");
                if (!remaining().starts_with("]"))
                {
                    do
                    {
                        if (!result.effects.insert(quoted()).second)
                        {
                            fail("duplicate profile effect");
                        }
                    } while (consume_comma());
                }

                expect("]");
            }
            else if (key == "stores")
            {
                json_object([&](const std::string &name) {
                    std::string root;
                    HttpGrant http;
                    bool http_fields = false;
                    json_object([&](const std::string &field) {
                        if (field == "allowedRoot")
                        {
                            root = quoted();
                        }
                        else if (field == "credential")
                        {
                            auto alias = quoted();
                            if (!valid_identifier(alias))
                            {
                                fail("invalid profile store credential alias");
                            }

                            result.smb_credentials.emplace(name, std::move(alias));
                        }
                        else
                        {
                            http_fields = true;
                            if (field == "endpoint")
                            {
                                http.endpoint = quoted();
                            }
                            else if (field == "method")
                            {
                                http.method = quoted();
                            }
                            else if (field == "authorization")
                            {
                                http.authorization = quoted();
                            }
                            else if (field == "receiptRoot")
                            {
                                http.receipt_root = quoted();
                            }
                            else if (field == "idempotency")
                            {
                                http.idempotency = boolean_value().value;
                            }
                            else if (field == "headers")
                            {
                                json_object([&](const std::string &header) {
                                    auto value = quoted();
                                    if (!artifacts::valid_custom_header(header, value))
                                    {
                                        fail("Invalid HTTP header grant");
                                    }

                                    http.headers.emplace(header, std::move(value));
                                });
                            }
                            else
                            {
                                fail("unknown profile store field: " + field);
                            }
                        }
                    });
                    if (http_fields)
                    {
                        if (!root.empty() || result.smb_credentials.contains(name) ||
                            !artifacts::valid_http_endpoint(http.endpoint) ||
                            (http.method != "post" && http.method != "put") ||
                            (!http.authorization.empty() && !valid_identifier(http.authorization)))
                        {
                            fail("Invalid HTTP publication grant");
                        }

                        result.http_stores.emplace(name, std::move(http));
                        return;
                    }

                    if (root.empty())
                    {
                        fail("profile store requires an allowedRoot");
                    }

                    result.allowed_roots.emplace(name, std::move(root));
                });
            }
            else if (key == "secretAccess")
            {
                result.secrets = read_secret_access();
            }
            else if (key == "prepare")
            {
                preparation_grants(result);
            }
            else if (key == "managedInstall")
            {
                result.machine_install = managed_install_policy();
            }
            else if (key == "source")
            {
                quoted();
            }
            else if (key == "engines")
            {
                json_object([&](const std::string &) {
                    json_object([&](const std::string &field) {
                        if (field != "root")
                        {
                            fail("unknown profile engine field: " + field);
                        }

                        quoted();
                    });
                });
            }
            else
            {
                fail("unknown profile field: " + key);
            }
        });
        if (!fields.contains("schema") || !remaining().empty())
        {
            fail("expected a complete schema 1 operator profile");
        }

        return result;
    }

  private:
    static constexpr auto managed_revision_key = "revision";
    static constexpr auto managed_platform_key = "platform";
    static constexpr auto managed_component_key = "component";
    static constexpr auto managed_version_key = "version";
    static constexpr auto managed_payload_key = "payload";
    static constexpr auto managed_pin_key = "sha256";
    static constexpr auto managed_layout_pin_key = "layoutSha256";
    static constexpr auto managed_arguments_key = "arguments";

    provisioning::MachineInstallPolicy managed_install_policy()
    {
        using namespace provisioning;
        MachineInstallPolicy policy;
        json_object([&](const std::string &section) {
            const bool recipe = section == "recipes";
            if (!recipe && section != "grants")
            {
                fail("unknown managedInstall field: " + section);
            }

            json_object([&](const std::string &name) {
                if (name.empty() || name.find_first_not_of(
                                        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") !=
                                        std::string::npos)
                {
                    fail("managed install recipe names require letters, digits, underscores or hyphens");
                }

                unsigned revision = 0;
                std::optional<MachineComponent> component;
                std::optional<MachinePlatform> platform;
                std::optional<environment::Version> version;
                std::string payload, pin, layout_pin;
                std::vector<std::string> arguments;
                json_object([&](const std::string &field) {
                    if (field == managed_revision_key)
                    {
                        const auto value = quoted();
                        const auto end = value.data() + value.size();
                        const auto parsed = std::from_chars(value.data(), end, revision);
                        if (parsed.ec != std::errc{} || parsed.ptr != end || revision == 0)
                        {
                            fail("managed install revision must be a positive integer string");
                        }
                    }
                    else if (field == managed_platform_key)
                    {
                        const auto value = quoted();
                        for (const auto entry : machine_platforms)
                        {
                            if (value == platform_name(entry))
                            {
                                platform = entry;
                            }
                        }
                    }
                    else if (field == managed_component_key)
                    {
                        const auto value = quoted();
                        for (const auto entry : machine_components)
                        {
                            if (value == component_name(entry))
                            {
                                component = entry;
                            }
                        }
                    }
                    else if (recipe && field == managed_version_key)
                    {
                        version = environment::parse_version(quoted());
                    }
                    else if (recipe && field == managed_payload_key)
                    {
                        payload = quoted();
                    }
                    else if (recipe && field == managed_pin_key)
                    {
                        pin = quoted();
                    }
                    else if (recipe && field == managed_layout_pin_key)
                    {
                        layout_pin = quoted();
                        if (!valid_payload_pin(layout_pin))
                        {
                            fail("managed install layoutSha256 requires a lowercase SHA-256 pin");
                        }
                    }
                    else if (recipe && field == managed_arguments_key)
                    {
                        expect("[");
                        do
                        {
                            arguments.push_back(quoted());
                            if (arguments.back().empty() || arguments.back().find('\0') != std::string::npos)
                            {
                                fail("managed install arguments must be nonempty strings without NUL");
                            }
                        } while (consume_comma());

                        expect("]");
                    }
                    else
                    {
                        fail("unknown managed install recipe or grant field: " + field);
                    }
                });
                if (revision == 0 || !platform || !component)
                {
                    fail(
                        "managed install requires a revision, supported platform name and machine component");
                }

                const MachineInstallScope scope{revision, *platform, *component};
                if (recipe)
                {
                    if (!version || payload.empty() || payload.find('\0') != std::string::npos ||
                        !valid_payload_pin(pin) || arguments.empty())
                    {
                        fail("managed install recipe requires a numeric version, payload, lowercase SHA-256 "
                             "pin "
                             "and unattended arguments");
                    }

                    policy.recipes.emplace(name, MachineInstallRecipe{scope,
                                                                      *version,
                                                                      {from_utf8(payload), std::move(pin)},
                                                                      std::move(arguments),
                                                                      std::move(layout_pin)});
                }
                else
                {
                    policy.grants.emplace(name, scope);
                }
            });
        });
        return policy;
    }

    static bool valid_payload_pin(std::string_view pin)
    {
        constexpr auto sha256_digits = 64;
        constexpr std::string_view lower_hex = "0123456789abcdef";
        return pin.size() == sha256_digits && pin.find_first_not_of(lower_hex) == std::string_view::npos;
    }

    void preparation_grants(HostProfile &profile)
    {
        using environment::RequirementKind;
        json_object([&](const std::string &key) {
            const auto kind = key == environment::kind_name(RequirementKind::tool) ? RequirementKind::tool
                              : key == environment::kind_name(RequirementKind::sdk)
                                  ? RequirementKind::sdk
                                  : RequirementKind::runtime;
            if (kind == RequirementKind::runtime)
            {
                fail("unknown profile preparation kind: " + key);
            }

            json_object([&](const std::string &name) {
                using namespace provisioning;
                std::optional<environment::Version> version;
                std::string source_root, provider, payload, sha256;
                const auto fields = json_object([&](const std::string &field) {
                    if (field == "version")
                    {
                        version = environment::parse_version(quoted());
                        if (!version)
                        {
                            fail("preparation grant requires a numeric version");
                        }
                    }
                    else if (field == "sourceRoot")
                    {
                        source_root = quoted();
                    }
                    else if (field == "provider")
                    {
                        provider = quoted();
                    }
                    else if (field == "payload")
                    {
                        payload = quoted();
                    }
                    else if (field == "sha256")
                    {
                        sha256 = quoted();
                    }
                    else
                    {
                        fail("unknown profile preparation field: " + field);
                    }
                });
                if (!version)
                {
                    fail("preparation grant requires a version");
                }

                const environment::RequirementId id{kind, name};
                if (fields.contains("sourceRoot"))
                {
                    if (fields.size() != 2 || source_root.empty())
                    {
                        fail("a staged grant requires only version and sourceRoot");
                    }

                    profile.preparation.emplace(id, Grant{*version, StagedDirectory{from_utf8(source_root)}});
                }
                else
                {
                    if (payload.empty() || !valid_payload_pin(sha256))
                    {
                        fail("a provider grant requires a payload and a lowercase SHA-256 pin");
                    }

                    if (provider == "archive")
                    {
                        profile.preparation.emplace(
                            id, Grant{*version, ManagedArchive{from_utf8(payload), sha256}});
                    }
                    else if (provider == "installer")
                    {
                        profile.preparation.emplace(
                            id, Grant{*version, UnattendedInstaller{from_utf8(payload), sha256}});
                    }
                    else
                    {
                        fail("unknown preparation provider: " + provider);
                    }
                }
            });
        });
    }

    SecretProvider read_secret_provider(std::string_view name)
    {
        if (const auto provider = secret_provider(name))
        {
            return *provider;
        }

        fail("unsupported secret store provider");
    }

    SecretGrant read_secret_grant()
    {
        SecretGrant grant;
        constexpr std::pair<std::string_view, std::string SecretGrant::*> fields[]{
            {"definition", &SecretGrant::definition},
            {"workflow", &SecretGrant::workflow},
            {"step", &SecretGrant::step},
            {"scope", &SecretGrant::scope},
            {"identifier", &SecretGrant::identifier},
            {"version", &SecretGrant::version},
            {"identity", &SecretGrant::identity},
            {"consumer", &SecretGrant::consumer},
        };
        json_object([&](const std::string &key) {
            const auto field = std::ranges::find(fields, key, [](const auto &entry) { return entry.first; });
            if (field == std::end(fields))
            {
                fail("unknown secret grant field");
            }

            grant.*(field->second) = quoted();
        });
        if (grant.definition.empty() || grant.workflow.empty() || grant.step.empty() || grant.scope.empty() ||
            grant.identifier.empty() || grant.version.empty() || grant.consumer.empty())
        {
            fail("incomplete operator secret grant");
        }

        return grant;
    }

    SecretAccess read_secret_access()
    {
        SecretAccess access;
        json_object([&](const std::string &field) {
            if (field == "python")
            {
                access.python = quoted();
            }
            else if (field == "worker")
            {
                access.worker = quoted();
            }
            else if (field == "stores")
            {
                json_object([&](const std::string &alias) {
                    ApprovedSecretStore store;
                    const auto fields = json_object([&](const std::string &key) {
                        if (key == provider_field)
                        {
                            store.provider = read_secret_provider(quoted());
                        }
                        else if (key == "grants")
                        {
                            json_object([&](const std::string &name) {
                                store.grants.emplace(name, read_secret_grant());
                            });
                        }
                        else
                        {
                            fail("unknown secret access store field");
                        }
                    });
                    if (!fields.contains(std::string(provider_field)) || !fields.contains("grants"))
                    {
                        fail("operator secret store requires provider and grants");
                    }

                    access.stores.emplace(alias, std::move(store));
                });
            }
            else
            {
                fail("unknown secret access field");
            }
        });
        if (access.python.empty() || access.worker.empty())
        {
            fail("secret access requires operator Python and worker paths");
        }

        return access;
    }

    bool consume_comma()
    {
        if (!remaining().starts_with(","))
        {
            return false;
        }

        expect(",");
        return true;
    }

    template <typename ReadValue> std::set<std::string> json_object(ReadValue read)
    {
        std::set<std::string> fields;
        expect("{");
        if (!remaining().starts_with("}"))
        {
            do
            {
                const auto key = quoted();
                if (!fields.insert(key).second)
                {
                    fail("duplicate profile field: " + key);
                }

                expect(":");
                read(key);
            } while (consume_comma());
        }

        expect("}");
        return fields;
    }
};

using BoundImports = std::map<std::string, const VariableScope *, std::less<>>;

const VariableValue &external_value(const VariableReference &reference, const BoundImports &imports,
                                    const VariableScope *globals)
{
    const VariableScope *outer = globals;
    if (!reference.alias.empty())
    {
        const auto imported = imports.find(reference.alias);
        if (imported == imports.end())
        {
            throw std::invalid_argument(
                variable_diagnostic(reference.source, "unknown module alias '" + reference.alias + "'"));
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
                throw std::invalid_argument(variable_diagnostic(
                    reference.source,
                    "variable '" + reference.name + "' is private in module '" + reference.alias + "'"));
            }

            return *found->second.value;
        }
    }

    const auto qualifier = reference.alias.empty() ? "" : " in module '" + reference.alias + "'";
    throw std::invalid_argument(
        variable_diagnostic(reference.source, "unknown variable '" + reference.name + "'" + qualifier));
}

[[noreturn]] void binding_error(const VariableSource &source, std::string_view message)
{
    throw std::invalid_argument(variable_diagnostic(source, message));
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

std::optional<VariableValue> external_input(const Definition &file, ValueType type, std::string_view text)
{
    switch (type)
    {
    case ValueType::String:
        return std::string(text);
    case ValueType::Boolean:
        if (text == "true" || text == "false")
        {
            return text == "true";
        }

        return {};
    case ValueType::Integer:
        return parse_integer(text);
    case ValueType::Role:
    case ValueType::Configuration:
    case ValueType::Platform:
        return typed_enum(type, text);
    case ValueType::Store:
    case ValueType::Environment:
    case ValueType::Scene:
    case ValueType::ContentPolicy:
        if (text.starts_with('@') && names_resource(file, type, text.substr(1)))
        {
            return ResourceValue{type, std::string(text.substr(1))};
        }

        return {};
    }

    throw std::logic_error("Unknown parameter type");
}

void apply_inputs(Definition &file, const Inputs &inputs)
{
    for (const auto &[name, value] : inputs.explicit_values)
    {
        const auto binding = file.globals.find(name);
        if (binding == file.globals.end() || !binding->second.declared_type)
        {
            throw std::invalid_argument("Unknown public input: " + name);
        }
    }

    std::map<std::string, std::optional<std::string>, std::less<>> environment_values;
    for (auto &[name, variable] : file.globals)
    {
        if (!variable.declared_type)
        {
            continue;
        }

        const auto type = *variable.declared_type;
        const auto explicit_value = inputs.explicit_values.find(name);
        const bool supplied = explicit_value != inputs.explicit_values.end();
        const std::string *value = supplied ? &explicit_value->second : nullptr;
        if (!supplied && variable.environment_source && inputs.environment && !inputs.structural)
        {
            const auto &source = variable.environment_source->value;
            auto [cached, inserted] = environment_values.try_emplace(source);
            if (inserted)
            {
                cached->second = inputs.environment(source);
            }

            if (cached->second)
            {
                value = &*cached->second;
            }
        }

        if (value)
        {
            variable.value = external_input(file, type, *value);
            if (!variable.value)
            {
                binding_error(variable.source,
                              "invalid input '" + name + "': expected " + std::string(type_name(type)) +
                                  (supplied ? "" : " from env(" + variable.environment_source->value + ")"));
            }

            variable.reference.reset();
            variable.resource_literal.reset();
            variable.string_template.reset();
        }
        else if (!variable.value && !variable.reference && !variable.resource_literal &&
                 !variable.string_template)
        {
            if (!inputs.structural)
            {
                binding_error(variable.source, "missing required input '" + name + "'");
            }

            variable.value = UnboundInput{type};
            file.has_unbound_inputs = true;
        }
    }
}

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

enum class TemplateBinding
{
    Validate,
    Resolve,
};

void append_scalar(std::string &text, const VariableValue &value)
{
    switch (value_type(value))
    {
    case ValueType::String:
        text += std::get<std::string>(value);
        break;
    case ValueType::Boolean:
        text += std::get<bool>(value) ? "true" : "false";
        break;
    case ValueType::Integer:
        text += std::to_string(std::get<std::int64_t>(value));
        break;
    case ValueType::Role:
        text += build::role_name(std::get<build::BuildRole>(value));
        break;
    case ValueType::Configuration:
        text += build::configuration_name(std::get<build::BuildConfiguration>(value));
        break;
    case ValueType::Platform:
        text += build::platform_name(std::get<build::TargetPlatform>(value));
        break;
    default:
        throw std::logic_error("Expected a public scalar for interpolation");
    }
}

void require_public_scalar(const VariableValue &value, const VariableReference &reference)
{
    const auto type = value_type(value);
    if (std::ranges::find(resource_kinds, type) != std::end(resource_kinds))
    {
        binding_error(reference.source, "cannot interpolate " + std::string(type_name(type)) + " '" +
                                            reference.name + "': expected a public scalar");
    }
}

VariableValue bind_template(const StringTemplate &value, const Definition &file, const VariableScope &scope,
                            const BoundImports &imports, const VariableScope *globals, TemplateBinding mode)
{
    bool concrete = mode == TemplateBinding::Resolve;
    std::string result;
    size_t start = 0;
    for (const auto &[offset, reference] : value.interpolations)
    {
        const auto &substitution = lookup_value(file, scope, imports, globals, reference);
        require_public_scalar(substitution, reference);

        if (std::holds_alternative<UnboundInput>(substitution))
        {
            concrete = false;
        }

        if (concrete)
        {
            result.append(value.literal, start, offset - start);
            append_scalar(result, substitution);
            start = offset;
        }
    }

    if (!concrete)
    {
        return UnboundInput{ValueType::String};
    }

    result.append(value.literal, start, std::string::npos);
    return result;
}

void bind_variables(const Definition &file, VariableScope &scope, const BoundImports &imports,
                    const VariableScope *globals = nullptr, TemplateBinding mode = TemplateBinding::Resolve)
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

    struct Frame
    {
        VariableScope::iterator binding;
        size_t next_dependency = 0;
    };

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

                if (!visiting.insert(&target->second).second)
                {
                    std::string cycle;
                    for (auto link = std::ranges::find(chain, target, &Frame::binding); link != chain.end();
                         ++link)
                    {
                        cycle += link->binding->first + " -> ";
                    }

                    binding_error(reference->source, "cyclic variable binding: " + cycle + target->first);
                }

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
            const auto contextual =
                std::ranges::find(build_context_bindings, reference.name, &BuildContextBinding::name);
            if (reference.alias.empty() && contextual != std::end(build_context_bindings))
            {
                if (scope.contains(reference.name) || (globals && globals->contains(reference.name)) ||
                    file.secret_inputs.contains(reference.name))
                {
                    binding_error(reference.source, "ambiguous build-context variable '" + reference.name +
                                                        "' in package.name");
                }

                if (direct && contextual->type != ValueType::String)
                {
                    binding_error(reference.source, "package.name requires a string; interpolate '" +
                                                        reference.name + "' in a quoted template");
                }

                field.value.interpolations.push_back(
                    {field.value.literal.size(), contextual->key, reference.source.span});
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
    const Definition &file;
    const std::string &source_file;
    const FieldReads &reads;
    const BoundImports &imports;
    const VariableScope &scope;
    const VariableScope *globals;
};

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
            for (auto &[key, property] : store.http->body)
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
                    if (file.globals.contains(reference.name) ||
                        context->key == BuildContextVariable::Revision ||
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

struct PendingModule
{
    PendingModule(std::filesystem::path path, VariableScope &variables, Imports imports)
        : path(std::move(path)), variables(variables), imports(std::move(imports))
    {
    }

    std::filesystem::path path;
    VariableScope &variables;
    Imports imports;
    Imports::const_iterator next = imports.begin();
    BoundImports bound{};
};

void read_module(const std::filesystem::path &path, const ModuleImport &import, PendingModule &pending)
{
    std::ifstream stream(path, std::ios::binary);
    if (!stream)
    {
        throw std::invalid_argument(
            variable_diagnostic(import.source, "cannot open module '" + path_utf8(path) + "'"));
    }

    std::ostringstream contents;
    contents << stream.rdbuf();
    if (contents.bad())
    {
        throw std::invalid_argument(
            variable_diagnostic(import.source, "cannot read module '" + path_utf8(path) + "'"));
    }

    read_module_declarations(contents.str(), path_utf8(path), pending.variables, pending.imports);
    pending.next = pending.imports.begin();
}

BoundImports bind_modules(Definition &definition, Imports entry_imports, const std::filesystem::path &entry)
{
    std::error_code error;
    std::filesystem::path entry_path;
    if (!entry_imports.empty())
    {
        if (entry.empty())
        {
            throw std::invalid_argument(variable_diagnostic(entry_imports.begin()->second.source,
                                                            "module imports require an entry file path"));
        }

        entry_path = std::filesystem::canonical(entry, error);
        if (error)
        {
            throw std::invalid_argument(
                variable_diagnostic(entry_imports.begin()->second.source,
                                    "cannot resolve entry file '" + path_utf8(entry) + "'"));
        }
    }

    std::set<std::filesystem::path> active{entry_path};
    std::deque<PendingModule> pending;
    pending.emplace_back(entry_path, definition.globals, std::move(entry_imports));
    while (true)
    {
        auto &current = pending.back();
        if (current.next == current.imports.end())
        {
            if (pending.size() == 1)
            {
                return std::move(current.bound);
            }

            bind_variables(definition, current.variables, current.bound);
            active.erase(current.path);
            pending.pop_back();
            continue;
        }

        const auto &[alias, import] = *current.next++;
        const auto requested = current.path.parent_path() / import.path;
        const auto path = std::filesystem::canonical(requested, error);
        if (error || !std::filesystem::is_regular_file(path, error))
        {
            throw std::invalid_argument(
                variable_diagnostic(import.source, "cannot open module '" + path_utf8(requested) + "'"));
        }

        if (active.contains(path))
        {
            throw std::invalid_argument(
                variable_diagnostic(import.source, "cyclic module import '" + path_utf8(path) + "'"));
        }

        const auto [module, added] = definition.modules.try_emplace(path);
        current.bound.emplace(alias, &module->second);
        if (added)
        {
            active.insert(path);
            read_module(path, import, pending.emplace_back(path, module->second, Imports{}));
        }
    }
}

} // namespace dh::syntax

namespace dh
{
HostProfile parse_host_profile(std::string_view text)
{
    return syntax::Reader(text, false).profile();
}

void add_input(Inputs &inputs, std::string_view assignment)
{
    const auto delimiter = assignment.find('=');
    const auto name = assignment.substr(0, delimiter);
    if (delimiter == std::string_view::npos || !syntax::valid_identifier(name))
    {
        throw std::invalid_argument("Expected --input NAME=VALUE with a public parameter name");
    }

    if (!inputs.explicit_values.try_emplace(std::string(name), assignment.substr(delimiter + 1)).second)
    {
        throw std::invalid_argument("Duplicate input: " + std::string(name));
    }
}

Definition parse(std::string_view text, const std::filesystem::path &entry_file, const Inputs &inputs)
{
    syntax::Imports imports;
    syntax::FieldReads reads;
    const auto source_file = path_utf8(entry_file);
    auto definition = syntax::read_entry(text, source_file, imports, reads);
    for (const auto &[name, store] : definition.secret_inputs)
    {
        if (!definition.secret_stores.contains(store.value))
        {
            throw std::invalid_argument(at_source(store.source, "unknown secret store '" + store.value +
                                                                    "' for secret input '" + name + "'"));
        }
    }

    if (definition.edition == DefinitionEdition::Format2)
    {
        const auto imported = syntax::bind_modules(definition, std::move(imports), entry_file);
        if (!inputs.explicit_values.empty() || (!inputs.structural && inputs.environment))
        {
            // Validate the lexical default graph even when a higher-priority input supplies its value.
            auto declarations = definition.globals;
            syntax::apply_inputs(definition, {.structural = true});
            syntax::bind_variables(definition, definition.globals, imported, nullptr,
                                   syntax::TemplateBinding::Validate);
            definition.globals = std::move(declarations);
            definition.has_unbound_inputs = false;
        }

        syntax::apply_inputs(definition, inputs);
        syntax::bind_variables(definition, definition.globals, imported);
        for (auto &[name, pipeline] : definition.pipelines)
        {
            syntax::bind_variables(definition, pipeline.variables, imported, &definition.globals);
        }

        syntax::bind_definition_fields(definition, source_file, reads, imported);
    }
    else
    {
        syntax::apply_inputs(definition, inputs);
    }

    return definition;
}
} // namespace dh
