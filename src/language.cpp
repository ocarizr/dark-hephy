#include "language.hpp"
#include "environment.hpp"
#include "paths.hpp"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdint>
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
enum class EngineField
{
    Project,
    Scenes,
};

enum class BuildStepField
{
    Role,
    Configuration,
    Platform,
    Target,
    Scenes,
    Boot,
    Strict,
    Name,
    Archive,
    ContentPolicy,
    Container,
};

enum class StoreField
{
    Provider,
    Path,
    Transfer,
    Latest,
    Credential,
    Endpoint,
    Method,
    Authorization,
    Body,
    FileField,
    MetadataField,
    Headers,
    DigestHeader,
    SizeHeader,
    Encoding,
};

enum class PublishField
{
    To,
    Archive,
};

enum class EnvironmentMember
{
    Extends,
    Tool,
    Sdk,
};

enum class RequirementField
{
    Version,
};

inline constexpr std::string_view pipeline_environment_field = "environment";

template <typename Field> struct FieldSpec
{
    Field field;
    std::string_view spelling;
};

constexpr FieldSpec<EngineField> engine_fields[]{{EngineField::Project, "project"},
                                                 {EngineField::Scenes, "scenes"}};
constexpr FieldSpec<BuildStepField> build_fields[]{
    {BuildStepField::Role, "role"},          {BuildStepField::Configuration, "configuration"},
    {BuildStepField::Platform, "platform"},  {BuildStepField::Target, "target"},
    {BuildStepField::Scenes, "scenes"},      {BuildStepField::Boot, "boot"},
    {BuildStepField::Strict, "strict"},      {BuildStepField::Name, "name"},
    {BuildStepField::Archive, "archive"},    {BuildStepField::ContentPolicy, content::policy_keyword},
    {BuildStepField::Container, "container"}};
constexpr FieldSpec<content::PolicyField> content_policy_fields[]{
    {content::PolicyField::EditorContent, content::editor_content_field},
    {content::PolicyField::RestrictedContent, content::restricted_content_field},
    {content::PolicyField::UnlistedMaps, content::unlisted_maps_field},
    {content::PolicyField::RestrictedPaths, content::restricted_paths_field},
    {content::PolicyField::AllowedPaths, content::allowed_paths_field}};
constexpr build::BuildRole build_roles[]{build::BuildRole::Game, build::BuildRole::Editor,
                                         build::BuildRole::Client, build::BuildRole::Server,
                                         build::BuildRole::Program};
constexpr build::BuildConfiguration build_configurations[]{
    build::BuildConfiguration::Debug, build::BuildConfiguration::DebugGame,
    build::BuildConfiguration::Development, build::BuildConfiguration::Test,
    build::BuildConfiguration::Shipping};
constexpr build::TargetPlatform build_platforms[]{build::TargetPlatform::Windows,
                                                  build::TargetPlatform::Linux, build::TargetPlatform::MacOS};

constexpr FieldSpec<StoreField> store_fields[]{{StoreField::Provider, "provider"},
                                               {StoreField::Path, "path"},
                                               {StoreField::Transfer, "transfer"},
                                               {StoreField::Latest, "latest"},
                                               {StoreField::Credential, "credential"},
                                               {StoreField::Endpoint, "endpoint"},
                                               {StoreField::Method, "method"},
                                               {StoreField::Authorization, "authorization"},
                                               {StoreField::Body, "body"},
                                               {StoreField::FileField, "file_field"},
                                               {StoreField::MetadataField, "metadata_field"},
                                               {StoreField::Headers, "headers"},
                                               {StoreField::DigestHeader, "digest_header"},
                                               {StoreField::SizeHeader, "size_header"},
                                               {StoreField::Encoding, "encoding"}};
constexpr FieldSpec<PublishField> publish_fields[]{{PublishField::To, "to"},
                                                   {PublishField::Archive, "archive"}};

constexpr FieldSpec<EnvironmentMember> environment_members[]{{EnvironmentMember::Extends, "extends"},
                                                             {EnvironmentMember::Tool, "tool"},
                                                             {EnvironmentMember::Sdk, "sdk"}};
constexpr FieldSpec<RequirementField> requirement_fields[]{{RequirementField::Version, "version"}};

constexpr std::string_view format_two_version = "2";
enum class ParameterField
{
    Type,
    Default,
    Source,
};

constexpr FieldSpec<ParameterField> parameter_fields[]{
    {ParameterField::Type, "type"}, {ParameterField::Default, "default"}, {ParameterField::Source, "source"}};
constexpr FieldSpec<ValueType> value_types[]{{ValueType::String, "string"},
                                             {ValueType::Boolean, "boolean"},
                                             {ValueType::Integer, "integer"},
                                             {ValueType::Role, "role"},
                                             {ValueType::Configuration, "configuration"},
                                             {ValueType::Platform, "platform"},
                                             {ValueType::Store, "store"},
                                             {ValueType::Environment, "environment"},
                                             {ValueType::Scene, "scene"},
                                             {ValueType::ContentPolicy, content::policy_keyword}};

constexpr std::string_view secret_store_keyword = "secret_store";
constexpr std::string_view secret_input_keyword = "secret";
constexpr std::string_view secret_store_field = "store";
constexpr std::string_view secret_use_field = "input";
constexpr std::string_view provider_field = "provider";
constexpr std::string_view environment_source_function = "env";
constexpr std::string_view parameter_keyword = "parameter";
constexpr std::string_view variable_keyword = "let";
constexpr std::string_view export_keyword = "export";
constexpr std::string_view import_keyword = "import";
constexpr std::string_view module_extension = ".dh";

struct ModuleImport
{
    std::filesystem::path path;
    VariableSource source;
};

using Imports = std::map<std::string, ModuleImport, std::less<>>;
using FieldReads = std::map<size_t, std::variant<VariableReference, StringTemplate>>;

bool deferred_string(SourceLocation source)
{
    return source.token == SourceToken::VariableReference || source.token == SourceToken::StringTemplate;
}

std::string_view type_name(ValueType type)
{
    return std::ranges::find(value_types, type, &FieldSpec<ValueType>::field)->spelling;
}

template <typename Value>
std::optional<Value> enum_member(std::span<const Value> members, std::string_view spelling,
                                 std::string_view (*name)(Value))
{
    const auto match = std::ranges::find(members, spelling, name);
    return match == members.end() ? std::nullopt : std::optional{*match};
}

std::optional<std::int64_t> parse_integer(std::string_view token)
{
    if (token.empty())
    {
        return {};
    }

    const auto digits = token.starts_with('-') ? token.substr(1) : token;
    std::int64_t integer{};
    const auto end = token.data() + token.size();
    const auto [next, error] = std::from_chars(token.data(), end, integer);
    if (error != std::errc{} || next != end || (digits.size() > 1 && digits.starts_with('0')))
    {
        return {};
    }

    return integer;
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

struct BareInitializer
{
    std::string spelling;
};

using Initializer =
    std::variant<VariableValue, VariableReference, BareInitializer, Located<std::string>, StringTemplate>;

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

std::string variable_diagnostic(const VariableSource &source, std::string_view message)
{
    const auto diagnostic = at_source(source.span, message);
    return source.file.empty() ? diagnostic : source.file + ": " + diagnostic;
}

constexpr std::string_view interpolation_opener = "${";
constexpr std::string_view definition_punctuation = "{}[]=,()\"";

bool ascii_lower(char c)
{
    return c >= 'a' && c <= 'z';
}

bool ascii_digit(char c)
{
    return c >= '0' && c <= '9';
}

bool identifier_tail(char c)
{
    return ascii_lower(c) || ascii_digit(c) || c == '_';
}

bool valid_identifier(std::string_view token)
{
    return !token.empty() && ascii_lower(token.front()) && std::ranges::all_of(token, identifier_tail);
}

bool definition_space(std::string_view text)
{
    return text.starts_with(' ') || text.starts_with('\t') || text.starts_with('\n') ||
           text.starts_with("\r\n");
}

bool token_boundary(std::string_view text)
{
    return text.empty() || definition_space(text) || text.starts_with('#') ||
           definition_punctuation.find(text.front()) != std::string_view::npos;
}

std::string_view token_name(SourceToken kind)
{
    switch (kind)
    {
    case SourceToken::Identifier:
        return "an identifier";
    case SourceToken::String:
        return "a string";
    case SourceToken::Reference:
        return "a reference";
    case SourceToken::VariableReference:
        return "a variable reference";
    case SourceToken::StringTemplate:
        return "a string template";
    case SourceToken::UnboundInput:
        return "an unbound input";
    case SourceToken::Boolean:
        return "a boolean";
    case SourceToken::Integer:
        return "an integer";
    case SourceToken::Array:
        return "an array";
    case SourceToken::Object:
        return "an object";
    case SourceToken::End:
        return "end of input";
    case SourceToken::Other:
    case SourceToken::Unspecified:
        return "unexpected syntax";
    }

    throw std::logic_error("Unknown source token");
}

class Reader
{
  public:
    explicit Reader(std::string_view text, bool comments = true, std::string_view source_file = {})
        : input(text), offset(text.starts_with("\xef\xbb\xbf") ? 3 : 0), allow_comments(comments),
          source_file(source_file)
    {
    }

    dh::Definition read(Imports &imports, FieldReads &reads)
    {
        dh::Definition result;
        field_reads = &reads;
        result.edition = read_edition();
        while (!remaining().empty())
        {
            const auto declaration_start = location();
            auto declaration = word();
            if (explicit_values() && declaration == "engine" && !result.engine.provider.empty())
            {
                fail("duplicate engine declaration", declaration_start);
            }

            if (declaration == "engine" && result.engine.provider.empty())
            {
                result.engine = engine();
            }
            else if (declaration == "store")
            {
                const auto start = location();
                auto name = word();
                if (result.stores.contains(name))
                {
                    fail("duplicate store: " + name, start);
                }

                result.stores.emplace(std::move(name), store());
            }
            else if (explicit_values() && declaration == content::policy_keyword)
            {
                auto name = identifier_value("a content_policy name");
                if (result.content_policies.contains(name.value))
                {
                    fail("duplicate content_policy '" + name.value + "'", name.source);
                }

                result.content_policies.emplace(std::move(name.value),
                                                Located<content::Policy>{content_policy(), name.source});
            }
            else if (explicit_values() && declaration == secret_store_keyword)
            {
                auto name = identifier_value("a secret store alias");
                if (result.secret_stores.contains(name.value))
                {
                    fail("duplicate secret store '" + name.value + "'", name.source);
                }

                expect("{");
                expect(provider_field);
                expect("=");
                const auto provider = identifier_value("a secret provider");
                result.secret_stores.emplace(
                    std::move(name.value),
                    Located<SecretProvider>{read_secret_provider(provider.value), provider.source});
                expect("}");
            }
            else if (explicit_values() && declaration == secret_input_keyword)
            {
                auto name = identifier_value("a secret input alias");
                if (result.secret_inputs.contains(name.value))
                {
                    fail("duplicate secret input '" + name.value + "'", name.source);
                }

                result.secret_inputs.emplace(
                    std::move(name.value), secret_reference(secret_store_field, "a secret store reference"));
            }
            else if (declaration == pipeline_environment_field)
            {
                const auto start = location();
                auto name = word();
                if (result.environments.contains(name))
                {
                    fail("duplicate environment '" + name + "'", start);
                }

                result.environments.emplace(std::move(name),
                                            environment_declaration(span(start, SourceToken::Identifier)));
            }
            else if (declaration == "pipeline")
            {
                const auto start = location();
                auto name = word();
                if ((name != build_workflow &&
                     std::ranges::find(builtin_workflows, name) != std::end(builtin_workflows)) ||
                    name == reserved_lightbake_workflow || result.pipelines.contains(name))
                {
                    fail("duplicate or reserved workflow name",
                         explicit_values() ? start : SourceLocation{offset + 1});
                }

                result.pipelines.emplace(std::move(name), pipeline());
            }
            else if (explicit_values() && declaration == variable_keyword)
            {
                declare_variable(result.globals);
            }
            else if (explicit_values() && declaration == parameter_keyword)
            {
                declare_parameter(result.globals);
            }
            else if (explicit_values() && declaration == import_keyword)
            {
                declare_import(imports);
            }
            else if (explicit_values() && declaration == export_keyword)
            {
                variable_error("export is only allowed in a module declaration", declaration_start);
            }
            else
            {
                fail("unknown or duplicate declaration: " + declaration,
                     explicit_values() ? declaration_start : SourceLocation{offset + 1});
            }
        }

        if (result.engine.provider.empty())
        {
            if (!explicit_values() || result.pipelines.empty() ||
                !std::ranges::all_of(result.pipelines, [](const auto &entry) {
                    const auto &steps = entry.second.steps;
                    return !steps.empty() && steps.front().operation == Operation::UgsUpdate;
                }))
            {
                fail("missing engine declaration");
            }

            result.engine.provider = "unreal";
        }

        return result;
    }

    void read_module(VariableScope &variables, Imports &imports)
    {
        module_file = true;
        const bool format_two = read_edition() == DefinitionEdition::Format2;
        if (!format_two)
        {
            fail("expected format 2 module", {offset});
        }

        while (!remaining().empty())
        {
            const auto start = location();
            const auto declaration = word();
            if (declaration == import_keyword)
            {
                declare_import(imports);
            }
            else if (declaration == variable_keyword || declaration == export_keyword)
            {
                const bool exported = declaration == export_keyword;
                if (exported)
                {
                    expect(variable_keyword);
                }

                declare_variable(variables, exported);
            }
            else
            {
                fail("expected a module declaration (import, let or export let)", start);
            }
        }
    }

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
    std::string_view input;
    size_t offset;
    bool allow_comments;
    std::string_view source_file;
    bool diagnose_variable_source = false;
    FieldReads *field_reads = nullptr;
    bool module_file = false;
    DefinitionEdition edition = DefinitionEdition::Format1;

    bool explicit_values() const
    {
        return edition == DefinitionEdition::Format2;
    }

    DefinitionEdition read_edition()
    {
        const auto start = offset;
        const auto number = [&] {
            expect("format");
            const auto version = bare_token();
            if (version != definition_format_version && version != format_two_version)
            {
                fail("expected format 1 or format 2");
            }

            offset += version.size();
            return version;
        };

        if (number() == format_two_version)
        {
            edition = DefinitionEdition::Format2;
            offset = start;
            number();
            if (const auto invalid = invalid_utf8(input))
            {
                fail("invalid UTF-8", {*invalid + 1});
            }
        }

        return edition;
    }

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
        if (name == azure_key_vault_provider)
        {
            return SecretProvider::AzureKeyVault;
        }

        if (name == aws_secrets_manager_provider)
        {
            return SecretProvider::AwsSecretsManager;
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

    SourceLocation location()
    {
        remaining();
        return {offset + 1};
    }

    [[noreturn]] void variable_error(std::string_view message, SourceLocation source) const
    {
        throw std::invalid_argument(variable_diagnostic({source, std::string(source_file)}, message));
    }

    [[noreturn]] void fail(const std::string &message, SourceLocation source) const
    {
        if (module_file || diagnose_variable_source)
        {
            variable_error(message, source);
        }

        throw std::invalid_argument(at_source(source, message));
    }

    [[noreturn]] void fail(const std::string &message) const
    {
        fail(message, {offset + 1});
    }

    template <typename Field, size_t N>
    Field read_field(const FieldSpec<Field> (&catalog)[N], std::set<Field> &seen,
                     bool expect_assignment = true)
    {
        const auto start = location();
        const auto name = word();
        const auto match = std::ranges::find(catalog, name, &FieldSpec<Field>::spelling);
        if (match == std::end(catalog))
        {
            fail("unknown field: " + name, start);
        }

        if (!seen.insert(match->field).second)
        {
            fail("duplicate field: " + name, start);
        }

        if (expect_assignment)
        {
            expect("=");
        }

        return match->field;
    }

    Located<std::string> secret_reference(std::string_view key, std::string_view description)
    {
        expect("{");
        if (identifier_value("a field name").value != key)
        {
            fail("expected " + std::string(key));
        }

        expect("=");
        auto reference = reference_value(description);
        if (reference.value == environment::engine_default_recipe)
        {
            fail("expected an unqualified secret alias", reference.source);
        }

        expect("}");
        return reference;
    }

    Pipeline pipeline()
    {
        Pipeline result;
        expect("{");
        while (!remaining().starts_with("}"))
        {
            const auto start = location();
            const auto spelling = word();
            if (explicit_values() && spelling == variable_keyword)
            {
                declare_variable(result.variables);
                continue;
            }

            if (explicit_values() && spelling == parameter_keyword)
            {
                variable_error("parameter declarations are only allowed in the entry file", start);
            }

            if (spelling == pipeline_environment_field)
            {
                if (result.environment)
                {
                    fail("duplicate field: " + spelling, start);
                }

                expect("=");
                result.environment = reference_field<environment::RecipeId>("an environment reference");
                continue;
            }

            const auto operation = std::ranges::find(operations, spelling, &OperationSpec::spelling);
            if (operation == std::end(operations) || !operation->allowed_in_pipeline)
            {
                fail("unsupported operation: " + spelling, start);
            }

            Step step{operation->operation, {}, {}, span(start, SourceToken::Identifier)};
            if ((step.operation == Operation::Build || step.operation == Operation::Package) &&
                remaining().starts_with("{"))
            {
                build_step_options(step);
            }
            else if (step.operation == Operation::EditorBundle)
            {
                if (!explicit_values())
                {
                    fail("editor_bundle requires format 2", start);
                }

                step.editor_bundle = editor_bundle_options();
            }
            else if (step.operation == Operation::UgsUpdate)
            {
                if (!explicit_values())
                {
                    fail("ugs_update requires format 2", start);
                }

                expect("{");
                expect("channel");
                expect("=");
                const auto channel = identifier_value("a bare UGS update channel (live or preview)");
                if (channel.value != "live" && channel.value != "preview")
                {
                    fail("UGS update channel must be live or preview", channel.source);
                }

                step.ugs_update =
                    channel.value == "live" ? artifacts::UgsChannel::Live : artifacts::UgsChannel::Preview;
                expect("}");
            }
            else if (step.operation == Operation::Publish)
            {
                publish(step);
            }
            else if (step.operation == Operation::ConsumeSecret)
            {
                if (!explicit_values())
                {
                    fail("consume_secret requires format 2", start);
                }

                step.secret_input = secret_reference(secret_use_field, "a secret input reference");
            }
            else if (step.operation == Operation::Setup && remaining().starts_with("{"))
            {
                fail("setup is a bare operation");
            }

            result.steps.push_back(std::move(step));
        }

        if (result.steps.empty())
        {
            fail("empty pipeline");
        }

        expect("}");
        return result;
    }

    EnvironmentDeclaration environment_declaration(SourceLocation source)
    {
        EnvironmentDeclaration result{source, {}, {}};
        expect("{");
        while (!remaining().starts_with("}"))
        {
            const auto start = location();
            const auto spelling = word();
            const auto member =
                std::ranges::find(environment_members, spelling, &FieldSpec<EnvironmentMember>::spelling);
            if (member == std::end(environment_members))
            {
                fail("unknown environment member: " + spelling, start);
            }

            if (member->field == EnvironmentMember::Extends)
            {
                if (result.parent)
                {
                    fail("duplicate field: " + spelling, start);
                }

                expect("=");
                result.parent = reference_field<environment::RecipeId>("an environment reference");
                continue;
            }

            const auto kind = member->field == EnvironmentMember::Tool ? environment::RequirementKind::tool
                                                                       : environment::RequirementKind::sdk;
            const auto name_source = location();
            environment::RequirementId id{kind, word()};
            if (result.requirements.contains(id))
            {
                fail("duplicate " + spelling + " requirement '" + id.name + "'", name_source);
            }

            const auto name_span = span(name_source, SourceToken::Identifier);
            result.requirements.emplace(std::move(id),
                                        EnvironmentRequirement{name_span, requirement_version()});
        }

        expect("}");
        return result;
    }

    Located<environment::Version> requirement_version()
    {
        expect("{");
        std::set<RequirementField> seen;
        std::optional<Located<environment::Version>> version;
        while (!remaining().starts_with("}"))
        {
            read_field(requirement_fields, seen);
            version = numeric_version();
        }

        if (!version)
        {
            fail("missing required field: version");
        }

        expect("}");
        return *version;
    }

    Located<environment::Version> numeric_version()
    {
        const auto spelling = string_field();
        if (deferred_string(spelling.source))
        {
            return {{}, spelling.source};
        }

        if (const auto version = environment::parse_version(spelling.value))
        {
            return {*version, spelling.source};
        }

        fail("expected a version with one to four unsigned 32-bit decimal components", spelling.source);
    }

    EngineResource engine()
    {
        auto provider = explicit_values() ? identifier_value("a bare engine provider ID")
                                          : Located<std::string>{word(), {}};
        EngineResource result{std::move(provider.value), {}};
        result.provider_source = provider.source;
        expect("{");
        std::set<EngineField> seen;
        while (!remaining().starts_with("}"))
        {
            switch (read_field(engine_fields, seen))
            {
            case EngineField::Project: {
                auto project = string_field();
                if (project.value.empty() && !deferred_string(project.source))
                {
                    fail("expected a project path", project.source);
                }

                result.project = std::move(project.value);
                if (explicit_values())
                {
                    result.project_source = project.source;
                }

                break;
            }
            case EngineField::Scenes:
                expect_value_delimiter("{", "a scene map");
                while (!remaining().starts_with("}"))
                {
                    const auto start = location();
                    auto alias = word();
                    if (result.scenes.contains(alias))
                    {
                        fail("duplicate scene alias: " + alias, start);
                    }

                    expect("=");
                    result.scenes.emplace(std::move(alias), string_field());
                }

                expect("}");
                break;
            }
        }

        if (!seen.contains(EngineField::Project))
        {
            fail("missing required field: project");
        }

        expect("}");
        return result;
    }

    void read_http_field(HttpStore &store, StoreField field)
    {
        auto &options = store.options;
        switch (field)
        {
        case StoreField::Endpoint:
            options.endpoint = string_value().value;
            break;
        case StoreField::Method: {
            const auto value = identifier_value("post or put");
            if (value.value != "post" && value.value != "put")
            {
                fail("HTTP method must be post or put", value.source);
            }

            options.method = value.value == "post" ? artifacts::HttpMethod::Post : artifacts::HttpMethod::Put;
            break;
        }
        case StoreField::Authorization:
            store.authorization = reference_value("a secret input reference");
            break;
        case StoreField::FileField:
            options.file_field = string_value().value;
            break;
        case StoreField::MetadataField:
            options.metadata_field = string_value().value;
            break;
        case StoreField::DigestHeader:
            options.digest_header = string_value().value;
            break;
        case StoreField::SizeHeader:
            options.size_header = string_value().value;
            break;
        case StoreField::Encoding:
            if (identifier_value("json").value != "json")
            {
                fail("HTTP encoding must be json when specified");
            }

            options.json = true;
            break;
        case StoreField::Body:
        case StoreField::Headers:
            expect("{");
            while (!remaining().starts_with("}"))
            {
                if (field == StoreField::Headers)
                {
                    auto name = string_value().value;
                    expect("=");
                    auto value = string_value().value;
                    if (!artifacts::valid_custom_header(name, value) ||
                        !options.headers.emplace(std::move(name), std::move(value)).second)
                    {
                        fail("Invalid or duplicate HTTP request header");
                    }

                    continue;
                }

                auto name = identifier_value("an HTTP body property").value;
                expect("=");
                Located<std::variant<VariableValue, BuildContextVariable>> property;
                if (const auto source = field_read())
                {
                    property.source = *source;
                }
                else
                {
                    auto value = read_initializer();
                    if (auto *scalar = std::get_if<VariableValue>(&value.value))
                    {
                        property = {std::move(*scalar), value.source};
                    }
                    else
                    {
                        fail("Expected a public scalar or variable in HTTP body", value.source);
                    }
                }

                if (!store.body.emplace(std::move(name), std::move(property)).second)
                {
                    fail("Duplicate HTTP body property");
                }
            }

            expect("}");
            break;
        default:
            throw std::logic_error("Expected an HTTP store field");
        }
    }

    StoreResource store()
    {
        StoreResource result{};
        expect("{");
        std::set<StoreField> seen;
        while (!remaining().starts_with("}"))
        {
            const auto field = read_field(store_fields, seen);
            if (!explicit_values() && (field == StoreField::Transfer || field == StoreField::Latest))
            {
                fail(field == StoreField::Transfer ? "unknown field: transfer" : "unknown field: latest");
            }

            if (field >= StoreField::Endpoint)
            {
                if (!explicit_values())
                {
                    fail("HTTP publication requires format 2");
                }

                if (!result.http)
                {
                    result.http.emplace();
                }

                read_http_field(*result.http, field);
                continue;
            }

            if (field == StoreField::Credential)
            {
                if (!explicit_values())
                {
                    fail("unknown field: credential");
                }

                result.credential = reference_value("a secret input reference");
                continue;
            }

            if (field == StoreField::Transfer)
            {
                using artifacts::DirectoryTransfer;
                const auto transfer = identifier_value("a bare directory transfer mode");
                if (transfer.value != "copy" && transfer.value != "move")
                {
                    fail("unknown directory transfer: " + transfer.value, transfer.source);
                }

                result.archive.transfer =
                    transfer.value == "move" ? DirectoryTransfer::Move : DirectoryTransfer::Copy;
                continue;
            }

            if (field == StoreField::Latest)
            {
                result.archive.latest = boolean_value().value;
                continue;
            }

            auto value = field == StoreField::Provider && explicit_values()
                             ? identifier_value("a bare store provider ID")
                             : string_field();
            if (value.value.empty() && !deferred_string(value.source))
            {
                fail("expected a nonempty store field", value.source);
            }

            if (field == StoreField::Provider)
            {
                result.provider = std::move(value);
            }
            else
            {
                result.path = std::move(value);
            }
        }

        if (result.provider.value == artifacts::perforce_provider)
        {
            if (!explicit_values() || result.path.source.token != SourceToken::String ||
                !artifacts::valid_depot_path(result.path.value) || seen.size() != 2)
            {
                fail("Perforce store requires format 2 and a literal depot path");
            }
        }
        else if (result.provider.value == artifacts::http_provider && explicit_values())
        {
            if (!result.http || !seen.contains(StoreField::Method) ||
                !artifacts::valid_http_endpoint(result.http->options.endpoint) ||
                seen.contains(StoreField::Path) || seen.contains(StoreField::Transfer) ||
                seen.contains(StoreField::Latest) || seen.contains(StoreField::Credential))
            {
                fail("HTTP store requires a literal HTTPS endpoint and method");
            }

            const auto &http = *result.http;
            const auto &options = http.options;
            if ((seen.contains(StoreField::Body) && options.file_field.empty()) ||
                (seen.contains(StoreField::FileField) && !artifacts::valid_http_field(options.file_field)) ||
                (options.json && (options.file_field.empty() || http.body.contains(options.file_field))) ||
                (seen.contains(StoreField::MetadataField) && (options.json || options.file_field.empty())) ||
                !artifacts::valid_http_field(options.metadata_field) ||
                (!options.json && options.metadata_field == options.file_field) ||
                !artifacts::valid_http_field(options.digest_header) ||
                !artifacts::valid_http_field(options.size_header))
            {
                fail("Invalid HTTP body fields or response header contract");
            }
        }
        else if (result.http)
        {
            fail("HTTP fields require provider = http");
        }
        else if (!seen.contains(StoreField::Provider) || !seen.contains(StoreField::Path))
        {
            if (explicit_values())
            {
                fail(seen.contains(StoreField::Provider) ? "missing required field: path"
                                                         : "missing required field: provider");
            }

            fail("store requires provider and path");
        }

        expect("}");
        return result;
    }

    void publish(Step &step)
    {
        expect("{");
        std::set<PublishField> seen;
        while (!explicit_values() || !remaining().starts_with('}'))
        {
            const auto field = read_field(publish_fields, seen);
            if (field == PublishField::To)
            {
                step.publish_to = reference_field("a store reference");
            }
            else
            {
                if (!explicit_values())
                {
                    fail("unknown field: archive");
                }

                step.publish_archive = zip_format();
            }

            if (!explicit_values())
            {
                break;
            }
        }

        if (!step.publish_to)
        {
            fail("missing required field: to");
        }

        expect("}");
    }

    Located<PackageArchive> zip_format()
    {
        const auto literal = identifier_value("a bare archive format");
        if (literal.value != zip_archive_format)
        {
            fail("unknown package archive format: " + literal.value, literal.source);
        }

        return {PackageArchive::Zip, literal.source};
    }

    Located<bool> boolean_value()
    {
        const auto start = location();
        if (explicit_values() && value_kind() != SourceToken::Boolean)
        {
            wrong_type("a boolean");
        }

        const bool value = remaining().starts_with("true");
        if (!value && !remaining().starts_with("false"))
        {
            fail("expected a boolean", start);
        }

        expect(value ? "true" : "false");
        return {value, span(start, SourceToken::Boolean)};
    }

    template <typename Value, size_t N>
    Located<Value> build_value(const Value (&values)[N], std::string_view (*name)(Value),
                               std::string_view field)
    {
        if (const auto source = field_read())
        {
            return {{}, *source};
        }

        const auto literal =
            explicit_values() ? identifier_value("a bare " + std::string(field) + " member") : string_value();
        const auto match = enum_member<Value>(values, literal.value, name);
        if (!match)
        {
            fail("unknown build " + std::string(field) + ": " + literal.value, literal.source);
        }

        return {*match, literal.source};
    }

    content::Severity policy_severity()
    {
        constexpr std::string_view expected = "a bare severity member (ignore, report or block)";
        if (value_kind() != SourceToken::Identifier)
        {
            wrong_type(expected);
        }

        const auto literal = identifier_value(expected);
        const auto severity = content::parse_severity(literal.value);
        if (!severity)
        {
            fail("unknown content policy severity '" + literal.value + "'; expected ignore, report or block",
                 literal.source);
        }

        return *severity;
    }

    void policy_paths(std::vector<std::string> &paths, std::vector<SourceLocation> &locations)
    {
        const auto start = location();
        expect_value_delimiter("[", "an array of virtual path strings");
        if (remaining().starts_with("]"))
        {
            fail("content policy path list must be nonempty", start);
        }

        do
        {
            auto path = string_value();
            locations.push_back(path.source);
            paths.push_back(std::move(path.value));
            if (!remaining().starts_with(","))
            {
                break;
            }

            expect(",");
        } while (true);

        expect("]");
    }

    content::Policy content_policy()
    {
        using content::PolicyField;
        expect("{");
        content::Policy policy;
        std::set<PolicyField> seen;
        std::map<PolicyField, SourceLocation> fields;
        std::map<PolicyField, std::vector<SourceLocation>> paths;
        while (!remaining().starts_with("}"))
        {
            const auto field = read_field(content_policy_fields, seen);
            fields.emplace(field, location());
            switch (field)
            {
            case PolicyField::EditorContent:
                policy.editor_content = policy_severity();
                break;
            case PolicyField::RestrictedContent:
                policy.restricted_content = policy_severity();
                break;
            case PolicyField::UnlistedMaps:
                policy.unlisted_maps = policy_severity();
                break;
            case PolicyField::RestrictedPaths:
                policy_paths(policy.restricted_paths, paths[field]);
                break;
            case PolicyField::AllowedPaths:
                policy_paths(policy.allowed_paths, paths[field]);
                break;
            }
        }

        auto normalized = content::normalize_policy(std::move(policy));
        if (const auto *issue = std::get_if<content::Issue>(&normalized))
        {
            auto source = location();
            if (issue->path_index)
            {
                source = paths.at(*issue->field).at(*issue->path_index);
            }
            else if (issue->field && fields.contains(*issue->field))
            {
                source = fields.at(*issue->field);
            }

            fail(std::string(issue->message), source);
        }

        expect("}");
        return std::get<content::Policy>(std::move(normalized));
    }

    EditorBundleOptions editor_bundle_options()
    {
        enum class Field
        {
            Format,
            Name,
        };

        constexpr FieldSpec<Field> fields[]{{Field::Format, "format"}, {Field::Name, "name"}};
        expect("{");
        std::set<Field> seen;
        EditorBundleOptions result{EditorBundleFormat::Ugs};
        while (!remaining().starts_with("}"))
        {
            const auto key = read_field(fields, seen);
            if (key == Field::Format)
            {
                const auto source = location();
                if (word() != "ugs")
                {
                    fail("editor_bundle format must be ugs", source);
                }
            }
            else
            {
                auto name = string_field();
                if (deferred_string(name.source) || name.value.find('$') != std::string::npos)
                {
                    fail("editor_bundle name must be a stable literal", name.source);
                }

                result.name = std::move(name);
            }
        }

        expect("}");
        if (!seen.contains(Field::Format))
        {
            fail("editor_bundle requires format = ugs");
        }

        return result;
    }

    void build_step_options(Step &step)
    {
        expect("{");
        std::set<BuildStepField> seen;
        while (!remaining().starts_with("}"))
        {
            const auto field_start = location();
            const auto field = read_field(build_fields, seen, !explicit_values());
            if (((field == BuildStepField::Name || field == BuildStepField::Archive ||
                  field == BuildStepField::ContentPolicy || field == BuildStepField::Container) &&
                 (!explicit_values() || step.operation != Operation::Package)) ||
                (step.operation == Operation::Build &&
                 (field == BuildStepField::Scenes || field == BuildStepField::Boot ||
                  field == BuildStepField::Strict)))
            {
                const auto entry = std::ranges::find(build_fields, field, &FieldSpec<BuildStepField>::field);
                fail("unknown field: " + std::string(entry->spelling), field_start);
            }

            if (explicit_values())
            {
                expect("=");
            }

            switch (field)
            {
            case BuildStepField::Role:
                step.build.role = build_value(build_roles, build::role_name, "role");
                break;
            case BuildStepField::Configuration:
                step.build.configuration =
                    build_value(build_configurations, build::configuration_name, "configuration");
                break;
            case BuildStepField::Platform:
                step.build.platform = build_value(build_platforms, build::platform_name, "platform");
                break;
            case BuildStepField::Target: {
                auto target = string_field();
                if (!deferred_string(target.source) && !build::valid_target_name(target.value))
                {
                    fail("invalid build target name: expected an ASCII identifier", target.source);
                }

                step.build.target = std::move(target);
                break;
            }
            case BuildStepField::Scenes: {
                const auto array_start = location();
                expect_value_delimiter("[", "an array of scene references");
                std::vector<SceneReference> scenes;
                if (!remaining().starts_with("]"))
                {
                    scenes.push_back(reference_field<SceneId>("a scene reference"));
                    while (remaining().starts_with(","))
                    {
                        expect(",");
                        scenes.push_back(reference_field<SceneId>("a scene reference"));
                    }
                }

                expect("]");
                step.package.scenes = Located<std::vector<SceneReference>>{
                    std::move(scenes),
                    explicit_values() ? span(array_start, SourceToken::Array) : field_start};
                break;
            }
            case BuildStepField::Boot:
                step.package.boot = reference_field<SceneId>("a scene reference");
                break;
            case BuildStepField::Archive: {
                step.package.archive = zip_format();
                break;
            }
            case BuildStepField::Name: {
                auto name = string_field();
                step.package.name = Located<PackageName>{{std::move(name.value)}, name.source};
                break;
            }
            case BuildStepField::Container: {
                const auto literal = identifier_value("a bare container mode");
                static constexpr std::pair<std::string_view, PackageContainer> modes[]{
                    {"pak", PackageContainer::Pak},
                    {"iostore", PackageContainer::IoStore},
                    {"project_default", PackageContainer::ProjectDefault}};
                const auto mode =
                    std::ranges::find(modes, literal.value, [](const auto &entry) { return entry.first; });
                if (mode == std::end(modes))
                {
                    fail("unknown package container: " + literal.value, literal.source);
                }

                step.package.container = Located<PackageContainer>{mode->second, literal.source};
                break;
            }
            case BuildStepField::ContentPolicy:
                step.package.content_policy =
                    reference_field<content::PolicyId>(content::policy_reference_type);
                break;
            case BuildStepField::Strict: {
                if (const auto source = field_read())
                {
                    step.package.strict = Located<bool>{false, *source};
                    break;
                }

                step.package.strict = boolean_value();
                break;
            }
            }
        }

        expect("}");
    }

    SourceLocation span(SourceLocation start, SourceToken kind) const
    {
        return explicit_values() ? SourceLocation{start.byte, offset + 1 - start.byte, kind} : start;
    }

    std::string_view bare_token()
    {
        const auto text = remaining();
        size_t length = 0;
        while (!token_boundary(text.substr(length)) &&
               (explicit_values() || !std::isspace(static_cast<unsigned char>(text[length]))))
        {
            ++length;
        }

        return text.substr(0, length);
    }

    VariableReference named_reference(std::string_view token, SourceLocation source, std::string_view error)
    {
        const auto dot = token.find('.');
        auto name = token;
        std::string_view alias;
        if (dot != std::string_view::npos)
        {
            alias = token.substr(0, dot);
            name = token.substr(dot + 1);
        }

        if (!valid_identifier(name) || (dot != std::string_view::npos && !valid_identifier(alias)))
        {
            variable_error(std::string(error), source);
        }

        return {std::string(alias), std::string(name), {source, std::string(source_file)}};
    }

    VariableReference variable_reference()
    {
        const auto start = location();
        const auto token = bare_token().substr(1);
        offset += 1 + token.size();
        return named_reference(token, span(start, SourceToken::VariableReference),
                               "invalid variable reference: expected $name or $alias.name");
    }

    VariableReference interpolation()
    {
        const SourceLocation start{offset + 1};
        offset += interpolation_opener.size();
        const auto text = input.substr(offset);
        const auto end = text.find_first_of("}\"\r\n");
        if (end == std::string_view::npos || text[end] != '}')
        {
            variable_error("unclosed interpolation: expected '}'", start);
        }

        offset += end + 1;
        return named_reference(text.substr(0, end), span(start, SourceToken::StringTemplate),
                               "invalid interpolation: expected ${name} or ${alias.name}");
    }

    std::int64_t integer_literal(std::string_view token)
    {
        const auto integer = parse_integer(token);
        if (!integer)
        {
            fail("invalid integer literal");
        }

        return *integer;
    }

    Located<Initializer> read_initializer()
    {
        const auto start = location();
        const auto token = bare_token();
        switch (value_kind(false))
        {
        case SourceToken::VariableReference:
            return {variable_reference(), start};
        case SourceToken::String: {
            StringTemplate value;
            value.literal = quoted(&value.interpolations);
            if (!value.interpolations.empty())
            {
                return {std::move(value), start};
            }

            return {VariableValue{std::move(value.literal)}, start};
        }
        case SourceToken::Boolean:
            offset += token.size();
            return {VariableValue{token == "true"}, start};
        case SourceToken::Integer: {
            const auto integer = integer_literal(token);
            offset += token.size();
            return {VariableValue{integer}, start};
        }
        case SourceToken::Identifier:
            return {BareInitializer{identifier_value("an enum member").value}, start};
        case SourceToken::Reference:
            return {reference_value("a resource reference"), start};
        default:
            wrong_type("a scalar literal or variable reference");
        }
    }

    VariableValue enum_initializer(std::string_view spelling, std::optional<ValueType> expected,
                                   SourceLocation source)
    {
        if (expected)
        {
            if (auto value = typed_enum(*expected, spelling))
            {
                return std::move(*value);
            }

            fail("expected " + std::string(type_name(*expected)) + ", got bare identifier '" +
                     std::string(spelling) + "'",
                 source);
        }

        const auto role = enum_member<build::BuildRole>(build_roles, spelling, build::role_name);
        const auto configuration =
            enum_member<build::BuildConfiguration>(build_configurations, spelling, build::configuration_name);
        const auto platform =
            enum_member<build::TargetPlatform>(build_platforms, spelling, build::platform_name);
        if ((role.has_value() + configuration.has_value() + platform.has_value()) > 1)
        {
            fail("ambiguous enum initializer '" + std::string(spelling) + "'; use a typed parameter", source);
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

        fail("unknown enum initializer '" + std::string(spelling) + "'", source);
    }

    void set_initializer(Variable &variable, Located<Initializer> initializer)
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
                fail("expected " + std::string(type_name(*variable.declared_type)) + ", got string",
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
            variable.value = enum_initializer(bare->spelling, variable.declared_type, initializer.source);
            return;
        }

        auto &value = std::get<VariableValue>(initializer.value);
        if (variable.declared_type && value_type(value) != *variable.declared_type)
        {
            fail("expected " + std::string(type_name(*variable.declared_type)) + ", got " +
                     std::string(type_name(value_type(value))),
                 initializer.source);
        }

        variable.value = std::move(value);
    }

    Located<std::string> binding_name(const VariableScope &scope, std::string_view expected)
    {
        auto name = identifier_value(expected);
        if (scope.contains(name.value))
        {
            fail("duplicate variable '" + name.value + "'", name.source);
        }

        return name;
    }

    void declare_variable(VariableScope &scope, bool exported = false)
    {
        diagnose_variable_source = true;
        auto name = binding_name(scope, "a variable name");
        expect("=");
        Variable variable{{name.source, std::string(source_file)}, {}, {}, exported};
        set_initializer(variable, read_initializer());
        scope.emplace(std::move(name.value), std::move(variable));
        diagnose_variable_source = false;
    }

    void declare_parameter(VariableScope &scope)
    {
        diagnose_variable_source = true;
        auto name = binding_name(scope, "a parameter name");
        Variable parameter{{name.source, std::string(source_file)}, {}, {}};
        std::optional<Located<Initializer>> initializer;
        std::set<ParameterField> seen;
        expect("{");
        while (!remaining().starts_with('}'))
        {
            switch (read_field(parameter_fields, seen))
            {
            case ParameterField::Type: {
                const auto type = identifier_value("a parameter type");
                const auto match =
                    std::ranges::find(value_types, type.value, &FieldSpec<ValueType>::spelling);
                if (match == std::end(value_types))
                {
                    fail("unknown parameter type '" + type.value + "'", type.source);
                }

                parameter.declared_type = match->field;
                break;
            }
            case ParameterField::Default:
                initializer = read_initializer();
                break;
            case ParameterField::Source: {
                const auto function = identifier_value("env");
                if (function.value != environment_source_function)
                {
                    fail("expected env here", function.source);
                }

                expect("(");
                auto environment = string_value();
                const auto letter = [](char c) {
                    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
                };
                if (environment.value.empty() || !letter(environment.value.front()) ||
                    !std::ranges::all_of(environment.value,
                                         [&](char c) { return letter(c) || (c >= '0' && c <= '9'); }))
                {
                    fail("expected a portable environment variable name", environment.source);
                }

                expect(")");
                parameter.environment_source = std::move(environment);
                break;
            }
            }
        }

        if (!parameter.declared_type)
        {
            fail("missing required field: type");
        }

        if (initializer)
        {
            set_initializer(parameter, std::move(*initializer));
        }

        expect("}");
        scope.emplace(std::move(name.value), std::move(parameter));
        diagnose_variable_source = false;
    }

    void declare_import(Imports &imports)
    {
        diagnose_variable_source = true;
        auto path = string_value();
        auto relative_path = from_utf8(path.value);
        if (relative_path.has_root_path() || relative_path.extension() != module_extension)
        {
            fail("expected a relative .dh module path", path.source);
        }

        expect("as");
        auto alias = identifier_value("a module alias");
        if (!imports
                 .emplace(alias.value,
                          ModuleImport{std::move(relative_path), {path.source, std::string(source_file)}})
                 .second)
        {
            fail("duplicate module alias '" + alias.value + "'", alias.source);
        }

        diagnose_variable_source = false;
    }

    SourceToken value_kind(bool validate_integer = true)
    {
        const auto text = remaining();
        if (text.empty())
        {
            return SourceToken::End;
        }

        if (text.starts_with('['))
        {
            return SourceToken::Array;
        }

        if (text.starts_with('{'))
        {
            return SourceToken::Object;
        }

        if (text.starts_with('"'))
        {
            return SourceToken::String;
        }

        if (text.starts_with('@'))
        {
            return SourceToken::Reference;
        }

        if (text.starts_with('$'))
        {
            return SourceToken::VariableReference;
        }

        const auto token = bare_token();
        if (token == "true" || token == "false")
        {
            return SourceToken::Boolean;
        }

        if (!token.empty() && (ascii_digit(token.front()) || token.front() == '-'))
        {
            if (validate_integer)
            {
                integer_literal(token);
            }

            return SourceToken::Integer;
        }

        if (!token.empty() && (ascii_lower(token.front()) || (token.front() >= 'A' && token.front() <= 'Z')))
        {
            return SourceToken::Identifier;
        }

        return SourceToken::Other;
    }

    [[noreturn]] void wrong_type(std::string_view expected)
    {
        const auto start = location();
        const auto kind = value_kind();
        const auto message = "expected " + std::string(expected) + ", got " + std::string(token_name(kind));
        if (kind == SourceToken::VariableReference)
        {
            variable_error(message, start);
        }

        fail(message, start);
    }

    Located<std::string> identifier_value(std::string_view expected)
    {
        const auto start = location();
        const auto token = bare_token();
        if (!valid_identifier(token))
        {
            if (value_kind() == SourceToken::Identifier)
            {
                fail("expected " + std::string(expected) + ", got an invalid identifier", start);
            }

            wrong_type(expected);
        }

        offset += token.size();
        return {std::string(token), span(start, SourceToken::Identifier)};
    }

    std::optional<SourceLocation> field_read()
    {
        if (!explicit_values() || !remaining().starts_with('$'))
        {
            return std::nullopt;
        }

        diagnose_variable_source = true;
        auto reference = variable_reference();
        diagnose_variable_source = false;
        const auto source = reference.source.span;
        field_reads->emplace(source.byte, std::move(reference));
        return source;
    }

    Located<std::string> string_value()
    {
        const auto start = location();
        auto value = quoted();
        return {std::move(value), span(start, SourceToken::String)};
    }

    Located<std::string> string_field()
    {
        if (const auto source = field_read())
        {
            return {{}, *source};
        }

        const auto start = location();
        StringTemplate value;
        value.literal = quoted(&value.interpolations);
        if (value.interpolations.empty())
        {
            return {std::move(value.literal), span(start, SourceToken::String)};
        }

        field_reads->emplace(start.byte, std::move(value));
        return {{}, span(start, SourceToken::StringTemplate)};
    }

    template <typename T = std::string> Located<T> reference_field(std::string_view expected)
    {
        if (const auto source = field_read())
        {
            return {{}, *source};
        }

        auto reference = reference_value(expected);
        return {T{std::move(reference.value)}, reference.source};
    }

    Located<std::string> reference_value(std::string_view expected)
    {
        if (!explicit_values())
        {
            return string_value();
        }

        const auto start = location();
        if (!remaining().starts_with('@'))
        {
            wrong_type(expected);
        }

        const auto token = bare_token().substr(1);
        if (token != environment::engine_default_recipe && !valid_identifier(token))
        {
            fail("invalid reference: expected @ followed by a name or " +
                     std::string(environment::engine_default_recipe),
                 start);
        }

        offset += 1 + token.size();
        return {std::string(token), span(start, SourceToken::Reference)};
    }

    std::string_view remaining()
    {
        while (offset < input.size())
        {
            if (allow_comments && input[offset] == '#')
            {
                while (offset < input.size() && input[offset] != '\n' &&
                       (!explicit_values() || input[offset] != '\r'))
                {
                    ++offset;
                }
            }
            else if (explicit_values() ? definition_space(input.substr(offset))
                                       : std::isspace(static_cast<unsigned char>(input[offset])))
            {
                ++offset;
            }
            else
            {
                break;
            }
        }

        return input.substr(offset);
    }

    std::string word()
    {
        if (explicit_values())
        {
            return identifier_value("an identifier").value;
        }

        remaining();
        auto start = offset;
        while (offset < input.size() &&
               (std::islower(static_cast<unsigned char>(input[offset])) ||
                std::isdigit(static_cast<unsigned char>(input[offset])) || input[offset] == '_'))
        {
            ++offset;
        }

        if (offset == start || !std::islower(static_cast<unsigned char>(input[start])))
        {
            fail("expected identifier");
        }

        return std::string(input.substr(start, offset - start));
    }

    void expect(std::string_view token)
    {
        if (!remaining().starts_with(token))
        {
            fail("expected " + std::string(token));
        }

        offset += token.size();
        if (std::isalnum(static_cast<unsigned char>(token.back())) && offset < input.size() &&
            (std::isalnum(static_cast<unsigned char>(input[offset])) || input[offset] == '_'))
        {
            fail("missing token boundary");
        }
    }

    void expect_value_delimiter(std::string_view delimiter, std::string_view expected)
    {
        if (explicit_values() && !remaining().starts_with(delimiter))
        {
            wrong_type(expected);
        }

        expect(delimiter);
    }

    std::string quoted(std::vector<Interpolation> *interpolations = nullptr)
    {
        if (!remaining().starts_with('"'))
        {
            if (explicit_values())
            {
                wrong_type("a string");
            }

            fail("expected a string");
        }

        ++offset;
        std::string value;
        while (offset < input.size())
        {
            const SourceLocation start{offset + 1};
            if (explicit_values() && input.substr(offset).starts_with(interpolation_opener))
            {
                if (!interpolations)
                {
                    variable_error(R"(expected a literal string; use \${ for literal text)", start);
                }

                interpolations->push_back({value.size(), interpolation()});
                continue;
            }

            char c = input[offset++];
            if (c == '"')
            {
                return value;
            }

            if (static_cast<unsigned char>(c) < 32)
            {
                fail("control character in string", explicit_values() ? start : SourceLocation{offset + 1});
            }

            if (c == '\\')
            {
                if (explicit_values() && input.substr(offset).starts_with(interpolation_opener))
                {
                    value += interpolation_opener;
                    offset += interpolation_opener.size();
                    continue;
                }

                if (offset == input.size() ||
                    (input[offset] != '\\' && input[offset] != '"' && input[offset] != '/'))
                {
                    fail("unsupported string escape",
                         explicit_values() && offset < input.size() ? start : SourceLocation{offset + 1});
                }

                c = input[offset++];
            }

            value += c;
        }

        fail("unterminated string");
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

    Reader(contents.str(), true, path_utf8(path)).read_module(pending.variables, pending.imports);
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
    auto definition = syntax::Reader(text, true, source_file).read(imports, reads);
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
