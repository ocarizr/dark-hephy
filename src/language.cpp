#include "language.hpp"
#include "paths.hpp"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <set>
#include <stdexcept>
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
};

enum class StoreField
{
    Provider,
    Path,
};

enum class PublishField
{
    To,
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

enum class ReferenceDomain
{
    Environment,
    Scene,
    Store,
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
    {BuildStepField::Role, "role"},         {BuildStepField::Configuration, "configuration"},
    {BuildStepField::Platform, "platform"}, {BuildStepField::Target, "target"},
    {BuildStepField::Scenes, "scenes"},     {BuildStepField::Boot, "boot"},
    {BuildStepField::Strict, "strict"}};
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
                                               {StoreField::Path, "path"}};
constexpr FieldSpec<PublishField> publish_fields[]{{PublishField::To, "to"}};

constexpr FieldSpec<EnvironmentMember> environment_members[]{{EnvironmentMember::Extends, "extends"},
                                                             {EnvironmentMember::Tool, "tool"},
                                                             {EnvironmentMember::Sdk, "sdk"}};
constexpr FieldSpec<RequirementField> requirement_fields[]{{RequirementField::Version, "version"}};

constexpr std::string_view format_two_version = "2";
constexpr std::string_view interpolation_opener = "${";
constexpr std::string_view definition_punctuation = "{}[]=,\"";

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

std::optional<size_t> invalid_utf8(std::string_view text)
{
    constexpr unsigned char continuation_mask = 0xc0;
    constexpr unsigned char continuation_prefix = 0x80;
    for (size_t start = 0; start < text.size();)
    {
        const auto lead = static_cast<unsigned char>(text[start]);
        if (lead < 0x80)
        {
            ++start;
            continue;
        }

        size_t length = 0;
        if (lead >= 0xc2 && lead <= 0xdf)
        {
            length = 2;
        }
        else if (lead >= 0xe0 && lead <= 0xef)
        {
            length = 3;
        }
        else if (lead >= 0xf0 && lead <= 0xf4)
        {
            length = 4;
        }

        if (!length || length > text.size() - start)
        {
            return start;
        }

        const auto second = static_cast<unsigned char>(text[start + 1]);
        // Reject overlong encodings, surrogate code points and values above U+10FFFF.
        if ((lead == 0xe0 && second < 0xa0) || (lead == 0xed && second > 0x9f) ||
            (lead == 0xf0 && second < 0x90) || (lead == 0xf4 && second > 0x8f))
        {
            return start;
        }

        for (size_t index = 1; index < length; ++index)
        {
            if ((static_cast<unsigned char>(text[start + index]) & continuation_mask) != continuation_prefix)
            {
                return start;
            }
        }

        start += length;
    }

    return std::nullopt;
}

class Reader
{
  public:
    explicit Reader(std::string_view text, bool comments = true)
        : input(text), offset(text.starts_with("\xef\xbb\xbf") ? 3 : 0), allow_comments(comments)
    {
    }

    dh::Definition read()
    {
        dh::Definition result;
        result.edition = read_edition();
        while (!remaining().empty())
        {
            const auto declaration_start = location();
            auto declaration = word();
            if (explicit_values() && declaration == "engine" && !result.engine.project.empty())
            {
                fail("duplicate engine declaration", declaration_start);
            }

            if (declaration == "engine" && result.engine.project.empty())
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
            else
            {
                fail("unknown or duplicate declaration: " + declaration,
                     explicit_values() ? declaration_start : SourceLocation{offset + 1});
            }
        }

        if (result.engine.project.empty())
        {
            fail("missing engine declaration");
        }

        return result;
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
                    json_object([&](const std::string &field) {
                        if (field != "allowedRoot")
                        {
                            fail("unknown profile store field: " + field);
                        }

                        root = quoted();
                    });
                    if (root.empty())
                    {
                        fail("profile store requires an allowedRoot");
                    }

                    result.allowed_roots.emplace(name, std::move(root));
                });
            }
            else if (key == "prepare")
            {
                preparation_grants(result);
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
                    constexpr auto sha256_digits = 64;
                    constexpr std::string_view lower_hex = "0123456789abcdef";
                    if (payload.empty() || sha256.size() != sha256_digits ||
                        sha256.find_first_not_of(lower_hex) != std::string::npos)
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

    [[noreturn]] void fail(const std::string &message, SourceLocation source) const
    {
        throw std::invalid_argument(at_source(source, message));
    }

    [[noreturn]] void fail(const std::string &message) const
    {
        fail(message, {offset + 1});
    }

    template <typename Field, size_t N>
    Field read_field(const FieldSpec<Field> (&catalog)[N], std::set<Field> &seen)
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

        expect("=");
        return match->field;
    }

    Pipeline pipeline()
    {
        Pipeline result;
        expect("{");
        while (!remaining().starts_with("}"))
        {
            const auto start = location();
            const auto spelling = word();
            if (spelling == pipeline_environment_field)
            {
                if (result.environment)
                {
                    fail("duplicate field: " + spelling, start);
                }

                expect("=");
                result.environment = environment_reference();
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
            else if (step.operation == Operation::Publish)
            {
                step.publish_to = publish();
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

    EnvironmentReference environment_reference()
    {
        auto name = reference_value(ReferenceDomain::Environment);
        return {{std::move(name.value)}, name.source};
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
                result.parent = environment_reference();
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
        const auto spelling = string_value();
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
                auto project = string_value();
                if (project.value.empty())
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
                    result.scenes.emplace(std::move(alias), string_value());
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

    StoreResource store()
    {
        StoreResource result{};
        expect("{");
        std::set<StoreField> seen;
        while (!remaining().starts_with("}"))
        {
            const auto field = read_field(store_fields, seen);
            auto value = field == StoreField::Provider && explicit_values()
                             ? identifier_value("a bare store provider ID")
                             : string_value();
            if (value.value.empty())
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

        if (!seen.contains(StoreField::Provider) || !seen.contains(StoreField::Path))
        {
            fail("store requires provider and path");
        }

        expect("}");
        return result;
    }

    Located<std::string> publish()
    {
        expect("{");
        std::set<PublishField> seen;
        if (explicit_values() && remaining().starts_with('}'))
        {
            fail("missing required field: to");
        }

        Located<std::string> to;
        do
        {
            read_field(publish_fields, seen);
            to = reference_value(ReferenceDomain::Store);
        } while (explicit_values() && !remaining().starts_with('}'));

        expect("}");
        return to;
    }

    template <typename Value, size_t N>
    Located<Value> build_value(const Value (&values)[N], std::string_view (*name)(Value),
                               std::string_view field)
    {
        const auto literal =
            explicit_values() ? identifier_value("a bare " + std::string(field) + " member") : string_value();
        const auto match = std::ranges::find(values, literal.value, name);
        if (match == std::end(values))
        {
            fail("unknown build " + std::string(field) + ": " + literal.value, literal.source);
        }

        return {*match, literal.source};
    }

    void build_step_options(Step &step)
    {
        expect("{");
        std::set<BuildStepField> seen;
        while (!remaining().starts_with("}"))
        {
            const auto field_start = location();
            const auto field = read_field(build_fields, seen);
            if (step.operation == Operation::Build &&
                (field == BuildStepField::Scenes || field == BuildStepField::Boot ||
                 field == BuildStepField::Strict))
            {
                const auto entry = std::ranges::find(build_fields, field, &FieldSpec<BuildStepField>::field);
                fail("unknown field: " + std::string(entry->spelling), field_start);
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
                auto target = string_value();
                if (!build::valid_target_name(target.value))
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
                    scenes.push_back(reference_value(ReferenceDomain::Scene));
                    while (remaining().starts_with(","))
                    {
                        expect(",");
                        scenes.push_back(reference_value(ReferenceDomain::Scene));
                    }
                }

                expect("]");
                step.package.scenes = Located<std::vector<SceneReference>>{
                    std::move(scenes),
                    explicit_values() ? span(array_start, SourceToken::Array) : field_start};
                break;
            }
            case BuildStepField::Boot:
                step.package.boot = reference_value(ReferenceDomain::Scene);
                break;
            case BuildStepField::Strict: {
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
                step.package.strict = Located<bool>{value, span(start, SourceToken::Boolean)};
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

    SourceToken value_kind()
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

        const auto token = bare_token();
        if (token == "true" || token == "false")
        {
            return SourceToken::Boolean;
        }

        if (!token.empty() && (ascii_digit(token.front()) || token.front() == '-'))
        {
            const auto digits = token.starts_with('-') ? token.substr(1) : token;
            std::int64_t integer{};
            const auto end = token.data() + token.size();
            const auto [next, error] = std::from_chars(token.data(), end, integer);
            if (error != std::errc{} || next != end || (digits.size() > 1 && digits.starts_with('0')))
            {
                fail("invalid integer literal");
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
        fail("expected " + std::string(expected) + ", got " + std::string(token_name(kind)), start);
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

    Located<std::string> string_value()
    {
        const auto start = location();
        auto value = quoted();
        return {std::move(value), span(start, SourceToken::String)};
    }

    Located<std::string> reference_value(ReferenceDomain domain)
    {
        if (!explicit_values())
        {
            return string_value();
        }

        auto expected = "an environment reference";
        if (domain == ReferenceDomain::Scene)
        {
            expected = "a scene reference";
        }
        else if (domain == ReferenceDomain::Store)
        {
            expected = "a store reference";
        }

        const auto start = location();
        if (!remaining().starts_with('@'))
        {
            wrong_type(expected);
        }

        const auto token = bare_token().substr(1);
        if (token != engine_default_environment && !valid_identifier(token))
        {
            fail("invalid reference: expected @ followed by a name or " +
                     std::string(engine_default_environment),
                 start);
        }

        if (domain != ReferenceDomain::Environment && token == engine_default_environment)
        {
            fail("expected " + std::string(expected) + ", got the built-in environment reference", start);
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

        const auto text = input.substr(offset);
        if (explicit_values() && text.starts_with('$') && text.size() > 1 && ascii_lower(text[1]))
        {
            fail("variable syntax is reserved");
        }

        return text;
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

    std::string quoted()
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
                fail(R"(interpolation syntax is reserved; use \${ for literal text)", start);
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
} // namespace dh::syntax

namespace dh
{
HostProfile parse_host_profile(std::string_view text)
{
    return syntax::Reader(text, false).profile();
}

Definition parse(std::string_view text)
{
    return syntax::Reader(text).read();
}
} // namespace dh
