#include "language.hpp"
#include "paths.hpp"
#include <algorithm>
#include <cctype>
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
        expect("format");
        expect(dh::definition_format_version);
        while (!remaining().empty())
        {
            auto declaration = word();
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

                result.environments.emplace(std::move(name), environment_declaration(start));
            }
            else if (declaration == "pipeline")
            {
                auto name = word();
                if ((name != build_workflow &&
                     std::ranges::find(builtin_workflows, name) != std::end(builtin_workflows)) ||
                    name == reserved_lightbake_workflow || result.pipelines.contains(name))
                {
                    fail("duplicate or reserved workflow name");
                }

                result.pipelines.emplace(std::move(name), pipeline());
            }
            else
            {
                fail("unknown or duplicate declaration: " + declaration);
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

            Step step{operation->operation, {}, {}, start};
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
        const auto start = location();
        return {{quoted()}, start};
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

            result.requirements.emplace(std::move(id),
                                        EnvironmentRequirement{name_source, requirement_version()});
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
        const auto start = location();
        const auto spelling = quoted();
        if (const auto version = environment::parse_version(spelling))
        {
            return {*version, start};
        }

        fail("expected a version with one to four unsigned 32-bit decimal components", start);
    }

    EngineResource engine()
    {
        EngineResource result{word(), {}};
        expect("{");
        std::set<EngineField> seen;
        while (!remaining().starts_with("}"))
        {
            switch (read_field(engine_fields, seen))
            {
            case EngineField::Project: {
                const auto start = location();
                result.project = quoted();
                if (result.project.empty())
                {
                    fail("expected a project path", start);
                }

                break;
            }
            case EngineField::Scenes:
                expect("{");
                while (!remaining().starts_with("}"))
                {
                    const auto start = location();
                    auto alias = word();
                    if (result.scenes.contains(alias))
                    {
                        fail("duplicate scene alias: " + alias, start);
                    }

                    expect("=");
                    result.scenes.emplace(std::move(alias), scene_string());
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
            auto value = scene_string();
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
        read_field(publish_fields, seen);
        auto to = scene_string();
        expect("}");
        return to;
    }

    template <typename Value, size_t N>
    Located<Value> build_value(const Value (&values)[N], std::string_view (*name)(Value),
                               std::string_view field)
    {
        const auto literal = scene_string();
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
                auto target = scene_string();
                if (!build::valid_target_name(target.value))
                {
                    fail("invalid build target name: expected an ASCII identifier", target.source);
                }

                step.build.target = std::move(target);
                break;
            }
            case BuildStepField::Scenes: {
                expect("[");
                std::vector<SceneReference> scenes;
                if (!remaining().starts_with("]"))
                {
                    scenes.push_back(scene_string());
                    while (remaining().starts_with(","))
                    {
                        expect(",");
                        scenes.push_back(scene_string());
                    }
                }

                expect("]");
                step.package.scenes = Located<std::vector<SceneReference>>{std::move(scenes), field_start};
                break;
            }
            case BuildStepField::Boot:
                step.package.boot = scene_string();
                break;
            case BuildStepField::Strict: {
                const auto start = location();
                const bool value = remaining().starts_with("true");
                if (!value && !remaining().starts_with("false"))
                {
                    fail("expected a boolean", start);
                }

                expect(value ? "true" : "false");
                step.package.strict = Located<bool>{value, start};
                break;
            }
            }
        }

        expect("}");
    }

    Located<std::string> scene_string()
    {
        const auto start = location();
        return {quoted(), start};
    }

    std::string_view remaining()
    {
        while (offset < input.size())
        {
            if (allow_comments && input[offset] == '#')
            {
                while (offset < input.size() && input[offset] != '\n')
                {
                    ++offset;
                }
            }
            else if (std::isspace(static_cast<unsigned char>(input[offset])))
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

    std::string quoted()
    {
        if (!remaining().starts_with('"'))
        {
            fail("expected a string");
        }

        ++offset;
        std::string value;
        while (offset < input.size())
        {
            char c = input[offset++];
            if (c == '"')
            {
                return value;
            }

            if (static_cast<unsigned char>(c) < 32)
            {
                fail("control character in string");
            }

            if (c == '\\')
            {
                if (offset == input.size() ||
                    (input[offset] != '\\' && input[offset] != '"' && input[offset] != '/'))
                {
                    fail("unsupported string escape");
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
