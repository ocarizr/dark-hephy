#include <algorithm>
#include <map>
#include <optional>
#include <ugs/config.hpp>

namespace dh::ugs
{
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

Result<void> require_depot_file(std::string_view path, std::string_view extension)
{
    const auto parts = path.substr(std::min(path.size(), size_t{2}));
    if (!path.starts_with("//") || parts.find('/') == path.npos || parts.starts_with('/') ||
        parts.find("//") != path.npos || parts.starts_with("./") || parts.starts_with("../") ||
        parts.find("/./") != path.npos || parts.find("/../") != path.npos || parts.find("...") != path.npos ||
        !parts.ends_with(extension) || parts.find_first_of("\\[]@#*%\"=,();") != path.npos ||
        std::ranges::any_of(parts, [](unsigned char c) { return c < 32 || c == 127; }) ||
        trim_config(parts) != parts)
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, "UGS requires an exact Perforce depot file path"});
    }

    return Result<void>::success();
}

void skip_field_space(std::string_view &value)
{
    value.remove_prefix(std::min(value.find_first_not_of(" \t"), value.size()));
}

bool ascii_letter(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

std::optional<std::string_view> take_field_value(std::string_view &value)
{
    if (value.starts_with('"'))
    {
        for (size_t index = 1; index < value.size(); ++index)
        {
            if (value[index] == '"')
            {
                const auto quoted = value.substr(1, index - 1);
                value.remove_prefix(index + 1);
                return quoted;
            }

            if (value[index] == '\\')
            {
                ++index;
                if (index == value.size() || value[index] == '\r' || value[index] == '\n')
                {
                    break;
                }
            }
        }

        return std::nullopt;
    }

    const auto size = std::min(value.find_first_of(" \t,()=\""), value.size());
    if (size == 0)
    {
        return std::nullopt;
    }

    const auto unquoted = value.substr(0, size);
    value.remove_prefix(size);
    return unquoted;
}

Result<std::map<std::string, std::string, std::less<>>> archive_fields(std::string_view value)
{
    const auto invalid = [] {
        return Result<std::map<std::string, std::string, std::less<>>>::failure(
            {ErrorCode::InvalidInput, "Malformed or ambiguous UGS Archives entry"});
    };
    if (!value.starts_with('('))
    {
        return invalid();
    }

    value.remove_prefix(1);
    std::map<std::string, std::string, std::less<>> fields;
    while (!value.empty())
    {
        skip_field_space(value);
        if (value.empty() || !ascii_letter(value.front()))
        {
            return invalid();
        }

        const auto end = std::ranges::find_if_not(
            value, [](char c) { return ascii_letter(c) || (c >= '0' && c <= '9') || c == '_'; });
        const auto length = static_cast<size_t>(end - value.begin());
        auto key = std::string(value.substr(0, length));
        std::ranges::transform(key, key.begin(), [](char c) {
            return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c;
        });
        value.remove_prefix(length);
        skip_field_space(value);
        if (!value.starts_with('='))
        {
            return invalid();
        }

        value.remove_prefix(1);
        skip_field_space(value);
        const auto field = take_field_value(value);
        if (!field || !fields.emplace(std::move(key), *field).second)
        {
            return invalid();
        }

        skip_field_space(value);
        if (value == ")" && fields.contains("name"))
        {
            return Result<std::map<std::string, std::string, std::less<>>>::success(std::move(fields));
        }

        if (!value.starts_with(','))
        {
            return invalid();
        }

        value.remove_prefix(1);
    }

    return invalid();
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

Result<void> observe_project_assignment(bool assignment, bool append, bool &assigned)
{
    if (assignment)
    {
        if (assigned && !append)
        {
            return Result<void>::failure(
                {ErrorCode::InvalidInput, "UGS Archives assignment overrides earlier entries"});
        }

        assigned = true;
    }

    return Result<void>::success();
}

bool is_editor_section(std::string_view section, std::string_view project, std::string_view path,
                       std::string_view archive)
{
    return section == project || section.empty() || section.find('*') != section.npos ||
           same_config_key(path, archive) ||
           same_config_key(section.substr(section.find_last_of('/') + 1),
                           project.substr(project.find_last_of('/') + 1));
}

Result<void> validate_editor_value(std::string_view raw, bool project_section, bool exact_path, bool append,
                                   bool legacy, const std::map<std::string, std::string, std::less<>> &fields,
                                   bool &found)
{
    const auto type = fields.find("type");
    const auto name = fields.find("name");
    const bool wrong_case_or_name = (type != fields.end() && type->second != "Editor") ||
                                    (!legacy && (name == fields.end() || name->second.empty()));
    if (!project_section || found || !exact_path || (legacy && append) || wrong_case_or_name ||
        !exact_editor_row(raw, legacy))
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, "Conflicting or misplaced UGS Editor archive discovery"});
    }

    found = true;
    return Result<void>::success();
}

Result<void> verify_archive_value(std::string_view value, std::string_view raw, std::string_view section,
                                  std::string_view project, std::string_view archive, bool append,
                                  bool legacy, bool &found)
{
    auto parsed =
        legacy ? Result<std::map<std::string, std::string, std::less<>>>::success() : archive_fields(value);
    if (auto *error = parsed.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &fields = *parsed.value_if();
    const auto type = fields.find("type");
    const auto depot = fields.find("depotpath");
    const auto path = legacy ? value : depot == fields.end() ? std::string_view{} : depot->second;
    const bool editor = type == fields.end() || same_config_key(type->second, "Editor");
    if (!editor || !is_editor_section(section, project, path, archive))
    {
        return Result<void>::success();
    }

    return validate_editor_value(raw, section == project, path == archive, append, legacy, fields, found);
}

Result<void> inspect_archive_row(std::string_view line, std::string_view raw, size_t equals,
                                 std::string_view section, std::string_view project, std::string_view archive,
                                 bool &has_archives, bool &found)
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
        return Result<void>::success();
    }

    auto assignment = observe_project_assignment(!legacy && section == project, append, has_archives);
    if (auto *error = assignment.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return verify_archive_value(trim_config(line.substr(equals + 1)), raw, section, project, archive, append,
                                legacy, found);
}

Result<void> verify_project_section(std::string_view section, std::string_view project,
                                    const std::optional<size_t> &insertion)
{
    if (same_config_key(section, project) && (section != project || insertion))
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, "UGS project section must match the exact depot path once"});
    }

    return Result<void>::success();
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

struct ConfigObservation
{
    std::optional<size_t> insertion;
    bool found;
};

Result<ConfigObservation> scan_config(std::string_view config, std::string_view project,
                                      std::string_view archive)
{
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
            auto valid = verify_project_section(section, project, insertion);
            if (auto *error = valid.error_if())
            {
                return Result<ConfigObservation>::failure(std::move(*error));
            }
        }
        else if (const auto equals = line.find('='); !line.starts_with(';') && equals != line.npos)
        {
            auto valid =
                inspect_archive_row(line, raw, equals, section, project, archive, has_archives, found);
            if (auto *error = valid.error_if())
            {
                return Result<ConfigObservation>::failure(std::move(*error));
            }
        }

        offset = end == config.npos ? config.size() : end + 1;
        if (section == project)
        {
            insertion = offset;
        }
    }

    return Result<ConfigObservation>::success(ConfigObservation{insertion, found});
}

} // namespace

Result<std::string> configure_ugs_archive(std::string_view config, std::string_view project,
                                          std::string_view archive, UgsArchiveSyntax syntax)
{
    auto project_path = require_depot_file(project, ".uproject");
    if (auto *error = project_path.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto archive_path = require_depot_file(archive, ".zip");
    if (auto *error = archive_path.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    if (config.find('\0') != config.npos)
    {
        return Result<std::string>::failure(
            {ErrorCode::InvalidInput, "UGS configuration requires UTF-8 text"});
    }

    const std::string_view newline = config.find("\r\n") == config.npos ? "\n" : "\r\n";
    auto observed = scan_config(config, project, archive);
    if (auto *error = observed.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    const auto &[insertion, found] = *observed.value_if();
    if (found)
    {
        return Result<std::string>::success(std::string(config));
    }

    return Result<std::string>::success(
        insert_archive_entry(config, project, archive, newline, insertion, syntax));
}

} // namespace dh::ugs
