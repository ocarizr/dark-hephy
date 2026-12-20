#include "darkhephy/perforce/perforce_source.hpp"
#include "darkhephy/platform_contracts/legacy/paths.hpp"
#include <algorithm>
#include <charconv>
#include <cstring>
#include <darkhephy/models/json_fields.hpp>
#include <darkhephy/platform_contracts/files.hpp>
#include <darkhephy/platform_contracts/process.hpp>
#include <fstream>
#include <ranges>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>

namespace dh::source_control
{
namespace fs = std::filesystem;

namespace
{
constexpr std::string_view ugs_bom = "\xef\xbb\xbf";
constexpr std::string_view ugs_legacy_key = "ZippedBinariesPath";
constexpr std::string_view ugs_archive_key = "Archives";

std::string_view trim_config(std::string_view text)
{
    constexpr std::string_view whitespace = " \t\r";
    const auto first = text.find_first_not_of(whitespace);
    return first == text.npos ? std::string_view{}
                              : text.substr(first, text.find_last_not_of(whitespace) - first + 1);
}

bool same_config_key(std::string_view left, std::string_view right)
{
    const auto lower_ascii = [](char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; };
    return std::ranges::equal(left, right, {}, lower_ascii, lower_ascii);
}

void require_depot_file(std::string_view path, std::string_view extension)
{
    const auto parts = path.substr(std::min(path.size(), size_t{2}));
    if (!path.starts_with("//") || parts.find('/') == path.npos || parts.starts_with('/') ||
        parts.find("//") != path.npos || parts.starts_with("./") || parts.starts_with("../") ||
        parts.find("/./") != path.npos || parts.find("/../") != path.npos || parts.find("...") != path.npos ||
        !parts.ends_with(extension) || parts.find_first_of("\\[]@#*%\"=,();") != path.npos ||
        std::ranges::any_of(parts, [](unsigned char c) { return c < 32 || c == 127; }) ||
        trim_config(parts) != parts)
    {
        throw std::invalid_argument("UGS requires an exact Perforce depot file path");
    }
}

std::map<std::string, std::string, std::less<>> archive_fields(std::string_view value)
{
    static const std::regex field(
        R"ugs([ \t]*([a-zA-Z][a-zA-Z0-9_]*)[ \t]*=[ \t]*(?:"((?:[^"\\]|\\.)*)"|([^ \t,()="]+))[ \t]*(,|\)))ugs");
    const auto invalid = [] { return std::invalid_argument("Malformed or ambiguous UGS Archives entry"); };
    if (!value.starts_with('('))
    {
        throw invalid();
    }

    value.remove_prefix(1);
    std::map<std::string, std::string, std::less<>> fields;
    while (!value.empty())
    {
        std::match_results<std::string_view::const_iterator> match;
        if (!std::regex_search(value.begin(), value.end(), match, field,
                               std::regex_constants::match_continuous))
        {
            throw invalid();
        }

        auto key = match[1].str();
        std::ranges::transform(key, key.begin(), [](char c) {
            return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c;
        });
        auto field_value = match[2].matched ? match[2].str() : match[3].str();
        if (!fields.emplace(std::move(key), std::move(field_value)).second)
        {
            throw invalid();
        }

        value.remove_prefix(match.length());
        if (match[4].str() == ")")
        {
            if (value.empty() && fields.contains("name"))
            {
                return fields;
            }

            throw invalid();
        }
    }

    throw invalid();
}

bool exact_editor_row(std::string_view raw, bool legacy)
{
    if (raw.empty())
    {
        return true;
    }

    return raw.front() != ' ' && raw.front() != '\t' &&
           (!legacy || trim_config(raw).size() == raw.size() - raw.ends_with('\r'));
}

void observe_project_assignment(bool assignment, bool append, bool &assigned)
{
    if (assignment)
    {
        if (assigned && !append)
        {
            throw std::invalid_argument("UGS Archives assignment overrides earlier entries");
        }

        assigned = true;
    }
}

bool is_editor_section(std::string_view section, std::string_view project, std::string_view path,
                       std::string_view archive)
{
    return section == project || section.empty() || section.find('*') != section.npos ||
           same_config_key(path, archive) ||
           same_config_key(section.substr(section.find_last_of('/') + 1),
                           project.substr(project.find_last_of('/') + 1));
}

void validate_editor_value(std::string_view raw, bool project_section, bool exact_path, bool append,
                           bool legacy, const decltype(archive_fields({})) &fields, bool &found)
{
    const auto type = fields.find("type");
    const bool wrong_case_or_name =
        (type != fields.end() && type->second != "Editor") || (!legacy && fields.at("name").empty());
    if (!project_section || found || !exact_path || (legacy && append) || wrong_case_or_name ||
        !exact_editor_row(raw, legacy))
    {
        throw std::invalid_argument("Conflicting or misplaced UGS Editor archive discovery");
    }

    found = true;
}

void verify_archive_value(std::string_view value, std::string_view raw, std::string_view section,
                          std::string_view project, std::string_view archive, bool append, bool legacy,
                          bool &found)
{
    const auto fields = legacy ? decltype(archive_fields(value)){} : archive_fields(value);
    const auto type = fields.find("type");
    const auto depot = fields.find("depotpath");
    const auto path = legacy ? value : depot == fields.end() ? std::string_view{} : depot->second;
    const bool editor = type == fields.end() || same_config_key(type->second, "Editor");
    if (!editor || !is_editor_section(section, project, path, archive))
    {
        return;
    }

    validate_editor_value(raw, section == project, path == archive, append, legacy, fields, found);
}

void inspect_archive_row(std::string_view line, std::string_view raw, size_t equals, std::string_view section,
                         std::string_view project, std::string_view archive, bool &has_archives, bool &found)
{
    auto key = trim_config(line.substr(0, equals));
    const bool append = key.starts_with('+');
    if (append)
    {
        key = trim_config(key.substr(1));
    }

    const bool legacy = same_config_key(key, ugs_legacy_key);
    if (!legacy && !same_config_key(key, ugs_archive_key))
    {
        return;
    }

    observe_project_assignment(!legacy && section == project, append, has_archives);

    verify_archive_value(trim_config(line.substr(equals + 1)), raw, section, project, archive, append, legacy,
                         found);
}

void verify_project_section(std::string_view section, std::string_view project,
                            const std::optional<size_t> &insertion)
{
    if (same_config_key(section, project) && (section != project || insertion))
    {
        throw std::invalid_argument("UGS project section must match the exact depot path once");
    }
}

std::string insert_archive_entry(std::string_view config, std::string_view project, std::string_view archive,
                                 std::string_view newline, std::optional<size_t> insertion,
                                 UgsArchiveSyntax syntax)
{
    std::string entry;
    const auto position = insertion.value_or(config.size());
    if (position > (config.starts_with(ugs_bom) ? ugs_bom.size() : 0) && config[position - 1] != '\n')
    {
        entry += newline;
    }

    if (!insertion)
    {
        entry += '[' + std::string(project) + ']';
        entry += newline;
    }

    if (syntax == UgsArchiveSyntax::Modern)
    {
        entry += "+Archives=(Name=\"Editor\", Type=\"Editor\", DepotPath=\"" + std::string(archive) + "\")";
    }
    else
    {
        entry += "ZippedBinariesPath=" + std::string(archive);
    }

    entry += newline;
    auto proposed = std::string(config);
    proposed.insert(position, entry);
    return proposed;
}
} // namespace

std::string configure_ugs_archive(std::string_view config, std::string_view project, std::string_view archive,
                                  UgsArchiveSyntax syntax)
{
    require_depot_file(project, ".uproject");
    require_depot_file(archive, ".zip");
    if (config.find('\0') != config.npos)
    {
        throw std::invalid_argument("UGS configuration requires UTF-8 text");
    }

    const std::string_view newline = config.find("\r\n") == config.npos ? "\n" : "\r\n";
    std::string_view section;
    std::optional<size_t> insertion;
    bool found = false;
    bool has_archives = false;
    size_t offset = config.starts_with(ugs_bom) ? ugs_bom.size() : 0;
    while (offset < config.size())
    {
        const auto end = config.find('\n', offset);
        const auto raw = config.substr(offset, end == config.npos ? end : end - offset);
        const auto line = trim_config(raw);
        if (line.starts_with('[') && line.ends_with(']'))
        {
            section = trim_config(line.substr(1, line.size() - 2));
            verify_project_section(section, project, insertion);
        }
        else if (const auto equals = line.find('='); !line.starts_with(';') && equals != line.npos)
        {
            inspect_archive_row(line, raw, equals, section, project, archive, has_archives, found);
        }

        offset = end == config.npos ? config.size() : end + 1;
        if (section == project)
        {
            insertion = offset;
        }
    }

    if (found)
    {
        return std::string(config);
    }

    return insert_archive_entry(config, project, archive, newline, insertion, syntax);
}

} // namespace dh::source_control
