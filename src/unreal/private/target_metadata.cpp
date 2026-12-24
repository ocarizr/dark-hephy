#include "target_metadata.hpp"
#include <algorithm>
#include <array>
#include <ranges>
#include <span>

namespace dh::unreal_target_metadata
{
namespace
{
using namespace build;
using namespace std::string_view_literals;

constexpr auto roles = std::to_array<std::pair<std::string_view, BuildRole>>({
    {"Game", BuildRole::Game},
    {"Editor", BuildRole::Editor},
    {"Client", BuildRole::Client},
    {"Server", BuildRole::Server},
    {"Program", BuildRole::Program},
});
constexpr auto configurations = std::to_array<std::pair<std::string_view, BuildConfiguration>>({
    {"Debug", BuildConfiguration::Debug},
    {"DebugGame", BuildConfiguration::DebugGame},
    {"Development", BuildConfiguration::Development},
    {"Test", BuildConfiguration::Test},
    {"Shipping", BuildConfiguration::Shipping},
});
constexpr auto platforms = std::to_array<std::pair<std::string_view, TargetPlatform>>({
    {"Win64", TargetPlatform::Windows},
    {"Linux", TargetPlatform::Linux},
    {"Mac", TargetPlatform::MacOS},
});

template <class Enum, size_t Size>
std::optional<Enum> named(std::string_view name,
                          const std::array<std::pair<std::string_view, Enum>, Size> &names)
{
    const auto entry = std::ranges::find(names, name, &std::pair<std::string_view, Enum>::first);
    if (entry != names.end())
    {
        return entry->second;
    }

    return std::nullopt;
}

constexpr auto letters = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_"sv;
constexpr auto word = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789"sv;

Result<void> skip_comments(std::string_view &input)
{
    for (;;)
    {
        input = trim(input);
        if (input.starts_with("//"))
        {
            const auto end = input.find_first_of("\r\n");
            input.remove_prefix(std::min(end, input.size()));
        }
        else if (input.starts_with("/*"))
        {
            const auto end = input.find("*/", 2);
            if (end == input.npos)
            {
                return Result<void>::failure({ErrorCode::InvalidInput, "Unterminated target rules comment"});
            }

            input.remove_prefix(end + 2);
        }
        else
        {
            return Result<void>::success();
        }
    }
}

Result<std::vector<std::string_view>> lex_rules(std::string_view input)
{
    std::vector<std::string_view> parts;
    while (!input.empty())
    {
        auto trivia = skip_comments(input);
        if (auto *error = trivia.error_if())
        {
            return Result<std::vector<std::string_view>>::failure(std::move(*error));
        }

        if (input.empty())
        {
            break;
        }

        size_t size = 1;
        if (input.front() == '"')
        {
            const auto end = input.find_first_of("\"\\\r\n", 1);
            if (end == input.npos || input[end] != '"')
            {
                return Result<std::vector<std::string_view>>::failure(
                    {ErrorCode::InvalidInput, "Uninterpreted string in target rules"});
            }

            size = end + 1;
        }
        else if (word.find(input.front()) != word.npos)
        {
            size = std::min(input.find_first_not_of(word), input.size());
        }

        parts.push_back(input.substr(0, size));
        input.remove_prefix(size);
    }

    return Result<std::vector<std::string_view>>::success(std::move(parts));
}

class Tokens
{
    std::span<const std::string_view> input_;

  public:
    explicit Tokens(std::span<const std::string_view> input) : input_(input)
    {
    }

    std::string_view current() const
    {
        return input_.empty() ? std::string_view{} : input_.front();
    }

    bool take(std::string_view token)
    {
        if (input_.empty() || current() != token)
        {
            return false;
        }

        input_ = input_.subspan(1);
        return true;
    }

    bool expect(std::initializer_list<std::string_view> tokens)
    {
        return std::ranges::all_of(tokens, [&](auto token) { return take(token); });
    }

    std::string_view identifier()
    {
        const auto value = current();
        if (value.empty() || letters.find(value.front()) == letters.npos)
        {
            return {};
        }

        input_ = input_.subspan(1);
        return value;
    }

    std::string_view module()
    {
        const auto value = current();
        if (!value.starts_with('"') || unquoted(value).empty())
        {
            return {};
        }

        input_ = input_.subspan(1);
        return unquoted(value);
    }
};

Result<void> unresolved_rules(std::string message)
{
    return Result<void>::failure({ErrorCode::InvalidInput, std::move(message)});
}

Result<void> read_imports(Tokens &tokens)
{
    bool references_ubt = false;
    while (tokens.take("using"))
    {
        if (tokens.take("UnrealBuildTool"))
        {
            if (!tokens.take(";"))
            {
                return unresolved_rules("Uninterpreted target rules syntax");
            }

            references_ubt = true;
        }
        else if (!tokens.expect({"System", ".", "Collections", ".", "Generic", ";"}))
        {
            return unresolved_rules("Uninterpreted target rules syntax");
        }
    }

    return references_ubt ? Result<void>::success()
                          : unresolved_rules("Target rules do not import UnrealBuildTool");
}

Result<void> read_attribute(Tokens &tokens, std::string_view attribute, TargetRules &result)
{
    if (attribute == "SupportedConfigurations" && tokens.expect({"UnrealTargetConfiguration", "."}))
    {
        if (const auto value = configuration(tokens.identifier()))
        {
            result.configurations.insert(*value);
            return Result<void>::success();
        }

        return unresolved_rules("Uninterpreted target configuration");
    }

    if (attribute == "SupportedPlatforms")
    {
        if (tokens.take("UnrealPlatformClass"))
        {
            if (!tokens.expect({".", "Desktop"}))
            {
                return unresolved_rules("Uninterpreted target platform");
            }

            for (const auto &[name, platform] : platforms)
            {
                result.platforms.insert(platform);
            }

            return Result<void>::success();
        }

        if (tokens.expect({"UnrealTargetPlatform", "."}))
        {
            if (const auto value = named(tokens.identifier(), platforms))
            {
                result.platforms.insert(*value);
                return Result<void>::success();
            }
        }

        return unresolved_rules("Uninterpreted target platform");
    }

    return unresolved_rules("Uninterpreted target attribute");
}

Result<void> read_attributes(Tokens &tokens, TargetRules &result)
{
    while (tokens.take("["))
    {
        const auto attribute = tokens.identifier();
        if (attribute.empty() || !tokens.take("("))
        {
            return unresolved_rules("Uninterpreted target attribute");
        }

        do
        {
            auto read = read_attribute(tokens, attribute, result);
            if (!read)
            {
                return read;
            }
        } while (tokens.take(","));

        if (!tokens.expect({")", "]"}))
        {
            return unresolved_rules("Uninterpreted target rules syntax");
        }
    }

    return Result<void>::success();
}

bool read_extra_modules(Tokens &tokens)
{
    if (!tokens.take("."))
    {
        return false;
    }

    if (tokens.take("Add"))
    {
        return tokens.take("(") && !tokens.module().empty() && tokens.expect({")", ";"});
    }

    if (!tokens.expect({"AddRange", "(", "new", "string", "[", "]", "{"}))
    {
        return false;
    }

    do
    {
        if (tokens.module().empty())
        {
            return false;
        }
    } while (tokens.take(",") && tokens.current() != "}");

    return tokens.expect({"}", ")", ";"});
}

Result<void> read_program_member(Tokens &tokens, std::string_view member, TargetRules &result)
{
    if (member == "LaunchModuleName")
    {
        const auto module = tokens.module();
        if (!valid_target_name(module))
        {
            return unresolved_rules("Uninterpreted Program launch module");
        }

        result.launch_module = module;
        return Result<void>::success();
    }

    if (member == "LinkType" && tokens.expect({"TargetLinkType", ".", "Monolithic"}))
    {
        return Result<void>::success();
    }

    constexpr std::string_view switches[]{"bCompileAgainstEngine", "bCompileAgainstCoreUObject",
                                          "bCompileAgainstApplicationCore", "bIsBuildingConsoleApplication",
                                          "bOutputToEngineBinaries"};
    if (std::ranges::find(switches, member) != std::end(switches) &&
        (tokens.take("true") || tokens.take("false")))
    {
        return Result<void>::success();
    }

    return unresolved_rules("Program target rules require evaluation");
}

struct RuleBody
{
    TargetRules &rules;
    std::set<std::string_view> program_members{};
    bool found_build_environment = false;

    Result<void> read_assignment(Tokens &tokens, std::string_view member);
    Result<void> read_environment(Tokens &tokens);
};

Result<void> RuleBody::read_environment(Tokens &tokens)
{
    if (!tokens.expect({"TargetBuildEnvironment", "."}))
    {
        return unresolved_rules("Uninterpreted target build environment");
    }

    const auto environment = tokens.identifier();
    if (environment != "Shared" && environment != "Unique")
    {
        return unresolved_rules("Uninterpreted target build environment");
    }

    rules.requires_unique_environment = environment == "Unique";
    found_build_environment = true;
    return Result<void>::success();
}

Result<void> RuleBody::read_assignment(Tokens &tokens, std::string_view member)
{
    if (member == "Type" && !rules.role)
    {
        if (!tokens.expect({"TargetType", "."}))
        {
            return unresolved_rules("Uninterpreted target rules syntax");
        }

        const auto type = tokens.identifier();
        if (type.empty())
        {
            return unresolved_rules("Expected an identifier in target rules");
        }

        rules.role = role(type);
        return Result<void>::success();
    }

    if (member == "DefaultBuildSettings" || member == "IncludeOrderVersion")
    {
        const auto version =
            member == "DefaultBuildSettings" ? "BuildSettingsVersion" : "EngineIncludeOrderVersion";
        if (tokens.expect({version, "."}) && !tokens.identifier().empty())
        {
            return Result<void>::success();
        }

        return unresolved_rules("Uninterpreted target rules syntax");
    }

    if (member == "BuildEnvironment" && !found_build_environment)
    {
        return read_environment(tokens);
    }

    if (program_members.insert(member).second)
    {
        return read_program_member(tokens, member, rules);
    }

    return unresolved_rules("Target rules require evaluation");
}

Result<void> read_rule_body(Tokens &tokens, TargetRules &result)
{
    RuleBody body{result};
    while (!tokens.take("}"))
    {
        const auto member = tokens.identifier();
        if (member == "ExtraModuleNames")
        {
            if (!read_extra_modules(tokens))
            {
                return unresolved_rules("Uninterpreted target rules syntax");
            }

            continue;
        }

        if (member.empty() || !tokens.take("="))
        {
            return unresolved_rules("Uninterpreted target rules syntax");
        }

        auto read = body.read_assignment(tokens, member);
        if (!read)
        {
            return read;
        }

        if (!tokens.take(";"))
        {
            return unresolved_rules("Uninterpreted target rules syntax");
        }
    }

    if (!result.role || !tokens.take("}") || !tokens.current().empty() ||
        (!body.program_members.empty() && result.role != BuildRole::Program))
    {
        return unresolved_rules("No unique literal TargetType in target rules");
    }

    return Result<void>::success();
}

Result<TargetRules> read_rules(std::string_view text, std::string_view target)
{
    if (!valid_target_name(target))
    {
        return Result<TargetRules>::failure({ErrorCode::InvalidInput, "Uninterpreted target name"});
    }

    auto input = lex_rules(text);
    if (auto *error = input.error_if())
    {
        return Result<TargetRules>::failure(std::move(*error));
    }

    Tokens tokens(*input.value_if());
    auto imports = read_imports(tokens);
    if (auto *error = imports.error_if())
    {
        return Result<TargetRules>::failure(std::move(*error));
    }

    TargetRules result{};
    auto attributes = read_attributes(tokens, result);
    if (auto *error = attributes.error_if())
    {
        return Result<TargetRules>::failure(std::move(*error));
    }

    const auto class_name = std::string(target) + "Target";
    if (!tokens.expect({"public", "class", class_name, ":", "TargetRules", "{", "public", class_name, "(",
                        "TargetInfo"}))
    {
        return Result<TargetRules>::failure({ErrorCode::InvalidInput, "Uninterpreted target rules syntax"});
    }

    const auto parameter = tokens.identifier();
    if (parameter.empty() || !tokens.expect({")", ":", "base", "(", parameter, ")", "{"}))
    {
        return Result<TargetRules>::failure({ErrorCode::InvalidInput, "Uninterpreted target rules syntax"});
    }

    auto body = read_rule_body(tokens, result);
    if (auto *error = body.error_if())
    {
        return Result<TargetRules>::failure(std::move(*error));
    }

    return Result<TargetRules>::success(std::move(result));
}

} // namespace

std::optional<BuildRole> role(std::string_view name)
{
    return named(name, roles);
}

std::optional<BuildConfiguration> configuration(std::string_view name)
{
    return named(name, configurations);
}

Result<TargetRules> target_rules(std::string_view text, std::string_view target)
{
    return read_rules(text, target);
}

std::optional<std::string_view> json_string(const Fields &fields, std::string_view key)
{
    return json::string_field(fields, key);
}
} // namespace dh::unreal_target_metadata
