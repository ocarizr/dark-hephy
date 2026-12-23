#include "target_metadata.hpp"
#include <algorithm>
#include <array>
#include <fstream>
#include <platform_contracts/bounded_metadata.hpp>
#include <ranges>
#include <result/throwing_boundary.hpp>
#include <sstream>
#include <stdexcept>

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

constexpr auto whitespace = " \t\r\n"sv;
constexpr auto letters = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_"sv;
constexpr auto word = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789"sv;

std::string_view trim(std::string_view text)
{
    const auto begin = text.find_first_not_of(whitespace);
    if (begin == text.npos)
    {
        return {};
    }

    return text.substr(begin, text.find_last_not_of(whitespace) - begin + 1);
}

std::string_view unquoted(std::string_view text)
{
    if (text.size() >= 2 && text.front() == '"' && text.back() == '"')
    {
        return text.substr(1, text.size() - 2);
    }

    return text;
}

class Tokens
{
    std::string_view input_;

  public:
    explicit Tokens(std::string_view input) : input_(input)
    {
        advance();
    }

    std::string_view current{};

    void advance()
    {
        for (;;)
        {
            input_ = trim(input_);
            if (input_.starts_with("//"))
            {
                const auto end = input_.find_first_of("\r\n");
                input_.remove_prefix(std::min(end, input_.size()));
            }
            else if (input_.starts_with("/*"))
            {
                const auto end = input_.find("*/", 2);
                if (end == input_.npos)
                {
                    throw std::runtime_error("Unterminated target rules comment");
                }

                input_.remove_prefix(end + 2);
            }
            else
            {
                break;
            }
        }

        if (input_.empty())
        {
            current = {};
            return;
        }

        auto size = size_t{1};
        if (input_.front() == '"')
        {
            const auto end = input_.find_first_of("\"\\\r\n", 1);
            if (end == input_.npos || input_[end] != '"')
            {
                throw std::runtime_error("Uninterpreted string in target rules");
            }

            size = end + 1;
        }
        else if (word.find(input_.front()) != word.npos)
        {
            size = std::min(input_.find_first_not_of(word), input_.size());
        }

        current = input_.substr(0, size);
        input_.remove_prefix(size);
    }

    bool take(std::string_view token)
    {
        if (current != token)
        {
            return false;
        }

        advance();
        return true;
    }

    void expect(std::initializer_list<std::string_view> tokens)
    {
        for (const auto token : tokens)
        {
            if (!take(token))
            {
                throw std::runtime_error("Uninterpreted target rules syntax");
            }
        }
    }

    std::string_view identifier()
    {
        if (current.empty() || letters.find(current.front()) == letters.npos)
        {
            throw std::runtime_error("Expected an identifier in target rules");
        }

        const auto result = current;
        advance();
        return result;
    }

    std::string_view module()
    {
        if (!current.starts_with('"') || unquoted(current).empty())
        {
            throw std::runtime_error("Uninterpreted module name in target rules");
        }

        const auto result = unquoted(current);
        advance();
        return result;
    }
};

void read_imports(Tokens &tokens)
{
    bool references_ubt = false;
    while (tokens.take("using"))
    {
        if (tokens.take("UnrealBuildTool"))
        {
            tokens.expect({";"});
            references_ubt = true;
        }
        else
        {
            tokens.expect({"System", ".", "Collections", ".", "Generic", ";"});
        }
    }

    if (!references_ubt)
    {
        throw std::runtime_error("Target rules do not import UnrealBuildTool");
    }
}

void read_attributes(Tokens &tokens, TargetRules &result)
{
    while (tokens.take("["))
    {
        const auto attribute = tokens.identifier();
        tokens.expect({"("});
        do
        {
            if (attribute == "SupportedConfigurations")
            {
                tokens.expect({"UnrealTargetConfiguration", "."});
                const auto value = configuration(tokens.identifier());
                if (!value)
                {
                    throw std::runtime_error("Uninterpreted target configuration");
                }

                result.configurations.insert(*value);
            }
            else if (attribute == "SupportedPlatforms")
            {
                if (tokens.take("UnrealPlatformClass"))
                {
                    tokens.expect({".", "Desktop"});
                    for (const auto &[name, platform] : platforms)
                    {
                        result.platforms.insert(platform);
                    }

                    continue;
                }

                tokens.expect({"UnrealTargetPlatform", "."});
                const auto value = named(tokens.identifier(), platforms);
                if (!value)
                {
                    throw std::runtime_error("Uninterpreted target platform");
                }

                result.platforms.insert(*value);
            }
            else
            {
                throw std::runtime_error("Uninterpreted target attribute");
            }
        } while (tokens.take(","));

        tokens.expect({")", "]"});
    }
}

void read_extra_modules(Tokens &tokens)
{
    tokens.expect({"."});
    if (tokens.take("Add"))
    {
        tokens.expect({"("});
        tokens.module();
        tokens.expect({")", ";"});
    }
    else
    {
        tokens.expect({"AddRange", "(", "new", "string", "[", "]", "{"});
        do
        {
            tokens.module();
        } while (tokens.take(",") && tokens.current != "}");

        tokens.expect({"}", ")", ";"});
    }
}

void read_program_member(Tokens &tokens, std::string_view member, TargetRules &result)
{
    if (member == "LaunchModuleName")
    {
        const auto module = tokens.module();
        if (!valid_target_name(module))
        {
            throw std::runtime_error("Uninterpreted Program launch module");
        }

        result.launch_module = module;
    }
    else if (member == "LinkType")
    {
        tokens.expect({"TargetLinkType", ".", "Monolithic"});
    }
    else if (member == "bCompileAgainstEngine" || member == "bCompileAgainstCoreUObject" ||
             member == "bCompileAgainstApplicationCore" || member == "bIsBuildingConsoleApplication" ||
             member == "bOutputToEngineBinaries")
    {
        if (!tokens.take("true"))
        {
            tokens.expect({"false"});
        }
    }
    else
    {
        throw std::runtime_error("Program target rules require evaluation");
    }
}

void validate_rules_result(bool found_type, const Tokens &tokens,
                           const std::set<std::string_view> &program_members, const TargetRules &result)
{
    if (!found_type || !tokens.current.empty() ||
        (!program_members.empty() && result.role != BuildRole::Program))
    {
        throw std::runtime_error("No unique literal TargetType in target rules");
    }
}

TargetRules read_rules(std::string_view text, std::string_view target)
{
    if (!valid_target_name(target))
    {
        throw std::runtime_error("Uninterpreted target name");
    }

    Tokens tokens(text);
    read_imports(tokens);

    TargetRules result{};
    read_attributes(tokens, result);

    const auto class_name = std::string(target) + "Target";
    tokens.expect(
        {"public", "class", class_name, ":", "TargetRules", "{", "public", class_name, "(", "TargetInfo"});
    const auto parameter = tokens.identifier();
    tokens.expect({")", ":", "base", "(", parameter, ")", "{"});

    bool found_type = false;
    bool found_build_environment = false;
    std::set<std::string_view> program_members;
    while (!tokens.take("}"))
    {
        const auto member = tokens.identifier();
        if (member == "ExtraModuleNames")
        {
            read_extra_modules(tokens);
            continue;
        }

        tokens.expect({"="});
        if (member == "Type" && !found_type)
        {
            tokens.expect({"TargetType", "."});
            const auto type = tokens.identifier();
            result.role = role(type);
            found_type = result.role.has_value();
        }
        else if (member == "DefaultBuildSettings")
        {
            tokens.expect({"BuildSettingsVersion", "."});
            tokens.identifier();
        }
        else if (member == "BuildEnvironment" && !found_build_environment)
        {
            tokens.expect({"TargetBuildEnvironment", "."});
            const auto environment = tokens.identifier();
            if (environment != "Shared" && environment != "Unique")
            {
                throw std::runtime_error("Uninterpreted target build environment");
            }

            result.requires_unique_environment = environment == "Unique";
            found_build_environment = true;
        }
        else if (member == "IncludeOrderVersion")
        {
            tokens.expect({"EngineIncludeOrderVersion", "."});
            tokens.identifier();
        }
        else if (program_members.insert(member).second)
        {
            read_program_member(tokens, member, result);
        }
        else
        {
            throw std::runtime_error("Target rules require evaluation");
        }

        tokens.expect({";"});
    }

    tokens.expect({"}"});
    validate_rules_result(found_type, tokens, program_members, result);

    return result;
}

constexpr auto installed_section = "[InstalledPlatforms]"sv;
constexpr auto installed_switch = "HasInstalledPlatformInfo"sv;
constexpr auto installed_array = "InstalledPlatformConfigurations"sv;

bool equal_folded(std::string_view a, std::string_view b)
{
    return std::ranges::equal(a, b, [](char x, char y) {
        const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c; };
        return lower(x) == lower(y);
    });
}

Fields row_fields(std::string_view text)
{
    if (!text.starts_with('(') || !text.ends_with(')'))
    {
        throw std::runtime_error("Malformed InstalledPlatformConfigurations row");
    }

    text = text.substr(1, text.size() - 2);
    Fields fields;
    while (!text.empty())
    {
        const auto assignment = text.find('=');
        if (assignment == text.npos)
        {
            throw std::runtime_error("Malformed installed platform field");
        }

        const auto key = trim(text.substr(0, assignment));
        text = trim(text.substr(assignment + 1));
        const auto start = text.starts_with('"') ? text.find('"', 1) : size_t{0};
        if (start == text.npos)
        {
            throw std::runtime_error("Unterminated installed platform field");
        }

        const auto end = text.find(',', start);
        const auto field = trim(text.substr(0, end));
        if (field.empty() || (start != 0 && !field.ends_with('"')) ||
            !fields.emplace(key, unquoted(field)).second)
        {
            throw std::runtime_error("Malformed or duplicate installed platform field");
        }

        text.remove_prefix(end == text.npos ? text.size() : end + 1);
    }

    return fields;
}
} // namespace

std::string read(const std::filesystem::path &path)
{
    return legacy::metadata_or_throw(platform::read_metadata(path));
}

std::optional<BuildRole> role(std::string_view name)
{
    return named(name, roles);
}

std::optional<BuildConfiguration> configuration(std::string_view name)
{
    return named(name, configurations);
}

std::optional<TargetRules> target_rules(std::string_view text, std::string_view target)
{
    try
    {
        return read_rules(text, target);
    }
    catch (const std::runtime_error &)
    {
        return std::nullopt;
    }
}

namespace
{
bool is_installed_row(std::string_view key)
{
    return key.size() > 1 && key.front() == '+' && equal_folded(key.substr(1), installed_array);
}

std::optional<InstalledVariant> parse_installed_variant(std::string_view value, std::string_view platform)
{
    const auto fields = row_fields(value);
    const auto platform_name = fields.find("PlatformName");
    if (platform_name == fields.end())
    {
        throw std::runtime_error("Installed platform row is missing PlatformName");
    }

    if (!equal_folded(platform_name->second, platform))
    {
        return std::nullopt;
    }

    const auto get = [&](std::string_view name, std::string_view fallback = {}) {
        const auto field = fields.find(name);
        return field == fields.end() ? fallback : field->second;
    };
    const auto type = role(get("PlatformType", "Game"));
    const auto config = configuration(get("Configuration"));
    const auto project = get("ProjectType", "Any");
    if (!type || !config || (project != "Any" && project != "Code" && project != "Content"))
    {
        throw std::runtime_error("Uninterpreted native installed platform variant");
    }

    const auto project_type = project == "Code"      ? ProjectType::Code
                              : project == "Content" ? ProjectType::Content
                                                     : ProjectType::Any;
    return InstalledVariant{*type, *config, project_type, std::string(get("Architecture")),
                            std::string(get("RequiredFile"))};
}
} // namespace

std::vector<InstalledVariant> installed_variants(std::string_view ini, std::string_view platform)
{
    std::vector<InstalledVariant> result;
    std::istringstream input{std::string(ini)};
    std::string line;
    bool in_section = false;
    bool enabled = false;
    bool saw_row = false;
    while (std::getline(input, line))
    {
        const auto text = trim(line);
        if (text.starts_with('['))
        {
            in_section = equal_folded(text, installed_section);
        }

        if (!in_section || text.empty() || text.starts_with(';'))
        {
            continue;
        }

        const auto equals = text.find('=');
        const auto key = trim(text.substr(0, equals));
        if (equals == text.npos)
        {
            continue;
        }

        const auto value = trim(text.substr(equals + 1));
        if (equal_folded(key, installed_switch))
        {
            enabled = equal_folded(value, "true");
        }
        else if (is_installed_row(key))
        {
            saw_row = true;
            if (auto variant = parse_installed_variant(value, platform))
            {
                result.push_back(std::move(*variant));
            }
        }
        else if (equal_folded(key, installed_array) ||
                 (key.size() > 1 && equal_folded(key.substr(1), installed_array)))
        {
            throw std::runtime_error("Uninterpreted installed platform array operation");
        }
    }

    if (!enabled || !saw_row)
    {
        throw std::runtime_error("Installed platform matrix is missing or disabled");
    }

    return result;
}

bool has_installed_override(std::string_view ini)
{
    std::istringstream input{std::string(ini)};
    std::string line;
    while (std::getline(input, line))
    {
        if (equal_folded(trim(line), installed_section))
        {
            return true;
        }
    }

    return false;
}

std::optional<std::string_view> json_string(const Fields &fields, std::string_view key)
{
    return json::string_field(fields, key);
}
} // namespace dh::unreal_target_metadata
