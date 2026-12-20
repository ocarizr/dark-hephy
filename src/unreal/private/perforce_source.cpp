#include "darkhephy/unreal/perforce_source.hpp"
#include "darkhephy/artifacts/artifacts.hpp"
#include "darkhephy/platform_contracts/legacy/paths.hpp"
#include "unreal_target_metadata.hpp"
#include <algorithm>
#include <charconv>
#include <cstring>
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
            if (same_config_key(section, project))
            {
                if (section != project || insertion)
                {
                    throw std::invalid_argument("UGS project section must match the exact depot path once");
                }

                insertion = end == config.npos ? config.size() : end + 1;
            }
        }
        else if (const auto equals = line.find('='); !line.starts_with(';') && equals != line.npos)
        {
            auto key = trim_config(line.substr(0, equals));
            const bool append = key.starts_with('+');
            if (append)
            {
                key = trim_config(key.substr(1));
            }

            const bool legacy = same_config_key(key, ugs_legacy_key);
            if (legacy || same_config_key(key, ugs_archive_key))
            {
                if (!legacy && section == project)
                {
                    if (has_archives && !append)
                    {
                        throw std::invalid_argument("UGS Archives assignment overrides earlier entries");
                    }

                    has_archives = true;
                }

                const auto value = trim_config(line.substr(equals + 1));
                const auto fields = legacy ? decltype(archive_fields(value)){} : archive_fields(value);
                const auto type = fields.find("type");
                const auto depot = fields.find("depotpath");
                const auto path = legacy ? value : depot == fields.end() ? std::string_view{} : depot->second;
                const bool editor = type == fields.end() || same_config_key(type->second, "Editor");
                const bool misplaced = section == project || section.empty() ||
                                       section.find('*') != section.npos || same_config_key(path, archive) ||
                                       same_config_key(section.substr(section.find_last_of('/') + 1),
                                                       project.substr(project.find_last_of('/') + 1));
                if (editor && misplaced)
                {
                    if (section != project || found || path != archive || (legacy && append) ||
                        (type != fields.end() && type->second != "Editor") ||
                        (!legacy && fields.at("name").empty()) ||
                        (!raw.empty() && (raw.front() == ' ' || raw.front() == '\t')) ||
                        (legacy && !raw.empty() &&
                         (trim_config(raw).size() != raw.size() - raw.ends_with('\r'))))
                    {
                        throw std::invalid_argument("Conflicting or misplaced UGS Editor archive discovery");
                    }

                    found = true;
                }
            }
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

namespace
{
constexpr auto source_binding = "DARKHEPHY_SOURCE";
constexpr auto workspace_setting = "DARKHEPHY_P4_ROOT";

std::string setting(const char *name)
{
    return platform::environment_value(name).value_or("");
}

bool in_workspace(const fs::path &path)
{
    const auto root = from_utf8(setting(workspace_setting));
    return root.is_absolute() && !path.empty() &&
           artifacts::contains_physical_path(fs::weakly_canonical(root), fs::weakly_canonical(path));
}

#ifdef _WIN32
constexpr auto path_characters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_.";
constexpr auto endpoint_characters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.-:_[]";
constexpr auto reserved_path_characters = "\\:*?\"<>|%@#";
constexpr auto lower_hex = "0123456789abcdef";
constexpr auto small_command_timeout_ms = 15000u;
constexpr auto inventory_timeout_ms = 600000u;
constexpr size_t small_output_limit = 1024 * 1024;
constexpr size_t inventory_limit = 128 * small_output_limit;
constexpr auto import_schema = "darkhephy-engine-import-v1";
constexpr auto multi_change_import_schema = "darkhephy-engine-import-v2";
constexpr auto perforce_empty = "17";
constexpr auto unused_config = ".darkhephy-unused-p4-config";
constexpr std::string_view code_extensions[]{
    ".c", ".cc",  ".cpp", ".inl", ".m",        ".mm",      ".rc",  ".cs",           ".csproj",
    ".h", ".hpp", ".usf", ".ush", ".uproject", ".uplugin", ".sln", ".native.verse", ".verse"};

using Row = std::map<std::string, std::string, std::less<>>;
using Rows = std::vector<Row>;

class EvidenceError : public std::runtime_error
{
  public:
    using std::runtime_error::runtime_error;
};

[[noreturn]] void fail(const char *reason)
{
    throw EvidenceError(reason);
}

bool valid_component(std::string_view value)
{
    return !value.empty() && !value.ends_with('.') && value.find_first_not_of(path_characters) == value.npos;
}

bool valid_scope(std::string_view relative)
{
    if (relative.empty())
    {
        return true;
    }

    return std::ranges::all_of(relative | std::views::split('/'), [](const auto &component) {
        return valid_component(std::string_view(component.begin(), component.end()));
    });
}

std::string generic(const fs::path &path)
{
    const auto utf8 = path.generic_u8string();
    return {utf8.begin(), utf8.end()};
}

bool unambiguous_relative_path(std::string_view path)
{
    if (invalid_utf8(path) || path.find_first_of(reserved_path_characters) != path.npos)
    {
        return false;
    }

    return std::ranges::all_of(path | std::views::split('/'), [](const auto &part) {
        const std::string_view name(part.begin(), part.end());
        return !name.empty() && !name.ends_with(' ') && !name.ends_with('.') &&
               name.find("...") == name.npos &&
               std::ranges::none_of(name, [](unsigned char c) { return c < ' ' || c == 127; });
    });
}

bool ssl_endpoint(std::string_view endpoint)
{
    return endpoint.starts_with("ssl:") || endpoint.starts_with("ssl4:");
}

std::int64_t number(std::string_view value)
{
    std::int64_t result = 0;
    const auto end = value.data() + value.size();
    const auto parsed = std::from_chars(value.data(), end, result);
    if (parsed.ec != std::errc{} || parsed.ptr != end || result <= 0)
    {
        fail("Invalid numeric Perforce evidence");
    }

    return result;
}

std::string_view field(const Row &row, std::string_view key)
{
    const auto entry = row.find(key);
    return entry != row.end() ? std::string_view(entry->second) : std::string_view{};
}

std::string decode(std::string_view raw, bool description)
{
    if (!raw.starts_with('"'))
    {
        return std::string(raw);
    }

    raw.remove_prefix(1);
    raw.remove_suffix(1);
    std::string value;
    for (size_t index = 0; index < raw.size(); ++index)
    {
        auto character = raw[index];
        if (character == '\\')
        {
            if (++index == raw.size())
            {
                fail("Incomplete escaped Perforce evidence");
            }

            character = raw[index];
            if (description && character == 'n')
            {
                character = '\n';
            }
            else if (description && character == 'r')
            {
                character = '\r';
            }
            else if (description && character == 't')
            {
                character = '\t';
            }
            else if (character != '\\' && character != '"' && character != '/')
            {
                fail("Unsupported escaped Perforce evidence");
            }
        }

        value += character;
    }

    return value;
}

bool requested_field(std::span<const std::string_view> keys, std::string_view key)
{
    return std::ranges::find(keys, key) != keys.end() ||
           (key.starts_with("View") && std::ranges::find(keys, "View0") != keys.end()) ||
           (key.starts_with("LimitView") && std::ranges::find(keys, "LimitView0") != keys.end());
}

Rows parse_response(std::string_view text, std::span<const std::string_view> keys, bool allow_no_matches)
{
    Rows result;
    while (!text.empty())
    {
        const auto end = text.find('\n');
        if (end == text.npos)
        {
            fail("Incomplete Perforce command response");
        }

        unreal_target_metadata::Fields row;
        try
        {
            row = unreal_target_metadata::json_fields(text.substr(0, end));
        }
        catch (const std::runtime_error &)
        {
            fail("Malformed tagged Perforce read response");
        }

        text.remove_prefix(end + 1);
        if (row.contains("severity"))
        {
            if (allow_no_matches && row.at("severity") == "2" && row.contains("generic") &&
                row.at("generic") == perforce_empty)
            {
                continue;
            }

            fail("Perforce rejected the read or returned a warning");
        }

        Row selected;
        for (const auto &[key, value] : row)
        {
            if (requested_field(keys, key))
            {
                selected.emplace(key, decode(value, key == "desc" || key == "Description"));
            }
        }

        if (selected.empty())
        {
            fail("Perforce returned an unexpected read record");
        }

        result.push_back(std::move(selected));
    }

    return result;
}

fs::path external_file(const fs::path &root, std::string_view configured)
{
    const auto path = from_utf8(configured);
    if (!path.is_absolute() || !fs::is_regular_file(path) ||
        artifacts::contains_physical_path(root, fs::canonical(path)))
    {
        fail("Perforce requires absolute operator files outside the workspace");
    }

    return fs::canonical(path);
}

bool opposite_update_path(std::string_view destination, std::string_view candidate)
{
    const auto base = destination.substr(0, destination.rfind('/') + 1);
    const auto leaf = destination.substr(base.size());
    const auto preview = artifacts::ugs_zip_name(artifacts::UgsChannel::Preview);
    const auto live = artifacts::ugs_zip_name(artifacts::UgsChannel::Live);
    const auto other = leaf == preview ? live : leaf == live ? preview : std::string_view{};
    const auto opposite = std::string(base) + std::string(other);
    return !other.empty() && _stricmp(std::string(candidate).c_str(), opposite.c_str()) == 0;
}

std::set<std::string, std::less<>> reviewed_publisher_paths(std::string_view destination)
{
    std::set<std::string, std::less<>> result{std::string(destination)};
    const auto additional = setting("DARKHEPHY_P4_PUBLISH_ADDITIONAL_PATHS");
    std::string_view configured(additional);
    if (configured.empty())
    {
        return result;
    }

    for (;;)
    {
        const auto separator = configured.find(';');
        const auto path = configured.substr(0, separator);
        if (!artifacts::valid_depot_path(path) || !path.ends_with(".zip") ||
            opposite_update_path(destination, path) || !result.emplace(path).second)
        {
            fail("Additional publisher grants must be distinct exact ZIP paths outside the opposite update "
                 "channel");
        }

        if (separator == configured.npos)
        {
            return result;
        }

        configured.remove_prefix(separator + 1);
    }
}

class Client
{
  public:
    Client() : Client(std::string_view{})
    {
    }

    explicit Client(std::string_view destination)
        : root(fs::canonical(
              from_utf8(setting(destination.empty() ? workspace_setting : "DARKHEPHY_P4_PUBLISH_ROOT")))),
          exe(external_file(root, setting("DARKHEPHY_P4_EXE"))),
          port(setting(destination.empty() ? "P4PORT" : "DARKHEPHY_P4_PUBLISH_PORT")),
          name(setting(destination.empty() ? "P4CLIENT" : "DARKHEPHY_P4_PUBLISH_CLIENT")),
          user(setting(destination.empty() ? "P4USER" : "DARKHEPHY_P4_PUBLISH_USER"))
    {
        const auto address = port.starts_with("ssl:") || port.starts_with("tcp:")     ? port.substr(4)
                             : port.starts_with("ssl4:") || port.starts_with("tcp4:") ? port.substr(5)
                                                                                      : port;
        const auto separator = address.rfind(':');
        const auto host = address.substr(0, separator);
        if (exe.extension() != ".exe" || !valid_component(name) || !valid_component(user) ||
            separator == address.npos || separator == 0 ||
            address.find_first_not_of(endpoint_characters) != address.npos ||
            number(address.substr(separator + 1)) > 65535 ||
            (address.front() != '[' && address.find(':') != separator) ||
            (!ssl_endpoint(port) && host != "127.0.0.1" && host != "[::1]" && host != "localhost"))
        {
            fail("Perforce requires an operator-selected TCP endpoint, executable, user and client");
        }

        const auto tickets =
            external_file(root, setting(destination.empty() ? "P4TICKETS" : "DARKHEPHY_P4_PUBLISH_TICKETS"));
        if (!destination.empty() &&
            (_stricmp(name.c_str(), setting("P4CLIENT").c_str()) == 0 ||
             _stricmp(user.c_str(), setting("P4USER").c_str()) == 0 || in_workspace(root) ||
             artifacts::contains_physical_path(root, fs::canonical(from_utf8(setting(workspace_setting)))) ||
             in_workspace(exe) || in_workspace(tickets) ||
             fs::equivalent(tickets, from_utf8(setting("P4TICKETS")))))
        {
            fail("Perforce publication requires a separate identity, ticket and client outside the source "
                 "workspace");
        }

        const auto unused_aliases = tickets.parent_path() / ".darkhephy-unused-p4-aliases";
        if (fs::exists(fs::symlink_status(unused_aliases)))
        {
            fail("Reserved operator Perforce aliases path is occupied");
        }

        for (auto directory = exe.parent_path(); !directory.empty(); directory = directory.parent_path())
        {
            if (fs::exists(fs::symlink_status(directory / unused_config)))
            {
                fail("Reserved Perforce configuration filename is occupied");
            }

            if (directory == directory.root_path())
            {
                break;
            }
        }

        process.environment.emplace("P4TICKETS", tickets);
        if (ssl_endpoint(port))
        {
            process.environment.emplace("P4TRUST", external_file(root, setting("P4TRUST")));
        }

        process.environment.emplace("P4PASSWD", "");
        process.environment.emplace("P4HOST", "");
        process.environment.emplace("P4ALIASES", unused_aliases);
        // P4 can persist connection preferences even during a read. A child of the
        // existing regular ticket file cannot be opened as an environment file.
        process.environment.emplace("P4ENVIRO", tickets / "unavailable");
        process.environment.emplace("P4CONFIG", unused_config);

        const auto info = one({"info"}, {"clientName", "clientRoot", "clientHost", "caseHandling"});
        const auto spec =
            one({"client", "-o", name}, {"Client", "Root", "Host", "Stream", "AltRoots0", "StreamAtChange",
                                         "View0", "Owner", "Options", "LimitView0"});
        if (!destination.empty())
        {
            stream = field(spec, "Stream");
            const auto prefix = stream + "/";
            if (!stream.empty() &&
                (!stream.starts_with("//") || !valid_scope(std::string_view(stream).substr(2)) ||
                 !destination.starts_with(prefix)))
            {
                fail("Publisher stream does not contain the granted archive");
            }

            const auto relative = stream.empty() ? destination.substr(destination.rfind('/') + 1)
                                                 : destination.substr(prefix.size());
            const auto mapping = "//" + name + "/" + std::string(relative);
            const auto view = field(spec, "View0");
            const bool exact = view == std::string(destination) + " " + mapping;
            const bool complete_stream = !stream.empty() && view == prefix + "... //" + name + "/...";
            const auto limit = field(spec, "LimitView0");
            const bool limited = limit == destination || limit == mapping;
            if (field(info, "clientName") != name || field(info, "caseHandling") != "insensitive" ||
                field(spec, "Client") != name || field(spec, "Owner") != user ||
                field(spec, "Host").empty() ||
                _stricmp(spec.at("Host").c_str(), std::string(field(info, "clientHost")).c_str()) != 0 ||
                !field(spec, "Options").starts_with("noallwrite") ||
                field(spec, "Options").find(" locked ") == std::string::npos || spec.contains("AltRoots0") ||
                spec.contains("StreamAtChange") || (!exact && !complete_stream) ||
                (!limit.empty() && !limited) ||
                std::ranges::any_of(spec,
                                    [](const auto &item) {
                                        return (item.first.starts_with("View") && item.first != "View0") ||
                                               (item.first.starts_with("LimitView") &&
                                                item.first != "LimitView0");
                                    }) ||
                !fs::equivalent(root, from_utf8(field(info, "clientRoot"))) ||
                !fs::equivalent(root, from_utf8(field(spec, "Root"))))
            {
                fail("Publisher client must be locked, host-bound and mapped to the single granted archive");
            }

            const auto approved_paths = reviewed_publisher_paths(destination);
            const auto protections = read({"protects", "//..."}, {"depotFile", "perm", "unmap"});
            for (const auto &rule : protections)
            {
                const auto permission = field(rule, "perm");
                const auto granted = field(rule, "depotFile");
                if (rule.contains("unmap") || granted.starts_with('-'))
                {
                    continue;
                }

                const bool outside_exact_client = limited && artifacts::valid_depot_path(granted) &&
                                                  granted.ends_with(".zip") &&
                                                  !opposite_update_path(destination, granted);
                if (permission == "admin" || permission == "super" ||
                    ((permission == "open" || permission == "write" || permission == "=open" ||
                      permission == "=write") &&
                     !approved_paths.contains(granted) && !outside_exact_client))
                {
                    fail(
                        "Publisher identity has mutable Perforce access outside the reviewed exact archives");
                }
            }

            publication_file = root / from_utf8(relative);
            const auto mapped =
                one({"where", std::string(destination)}, {"clientFile", "depotFile", "path", "unmap"});
            if (mapped.contains("unmap") || field(mapped, "depotFile") != destination ||
                field(mapped, "clientFile") != mapping ||
                from_utf8(field(mapped, "path")).lexically_normal() != publication_file.lexically_normal() ||
                fs::weakly_canonical(publication_file) != publication_file)
            {
                fail("Publisher archive mapping does not match the granted path");
            }

            return;
        }

        stream = field(spec, "Stream");
        const auto view = stream + "/... //" + name + "/...";
        if (field(info, "clientName") != name || field(spec, "Client") != name ||
            field(info, "caseHandling") != "insensitive" || !stream.starts_with("//") ||
            !valid_scope(std::string_view(stream).substr(2)) || field(spec, "View0") != view ||
            std::ranges::any_of(
                spec,
                [](const auto &item) { return item.first.starts_with("View") && item.first != "View0"; }) ||
            spec.contains("AltRoots0") || spec.contains("StreamAtChange") ||
            (!field(spec, "Host").empty() &&
             _stricmp(spec.at("Host").c_str(), info.at("clientHost").c_str()) != 0) ||
            !fs::equivalent(root, from_utf8(field(info, "clientRoot"))) ||
            !fs::equivalent(root, from_utf8(field(spec, "Root"))))
        {
            fail("Perforce client root, host, stream or view does not match the supported binding");
        }
    }

    std::string relative(const fs::path &path) const
    {
        const auto result = generic(fs::relative(path, root));
        if (result == ".")
        {
            return {};
        }

        if (!unambiguous_relative_path(result))
        {
            fail("Perforce project or engine path is outside the client or uses an unsupported mapping");
        }

        return result;
    }

    void check_mapping(const fs::path &anchor) const
    {
        const auto path = relative(anchor);
        const auto client_path = "//" + name + "/" + path;
        const auto row = one({"where", client_path}, {"clientFile", "depotFile", "path", "unmap"});
        if (row.contains("unmap") || field(row, "clientFile") != client_path ||
            field(row, "depotFile") != stream + "/" + path ||
            !fs::equivalent(anchor, from_utf8(field(row, "path"))))
        {
            fail("Perforce anchor does not map to the selected stream");
        }
    }

    Rows read(const std::vector<std::string> &command, std::initializer_list<std::string_view> keys,
              bool allow_empty = false, size_t capacity = small_output_limit) const
    {
        std::vector<std::string> args{"-p", port, "-u", user, "-c", name, "-ztag", "-Mj"};
        args.insert(args.end(), command.begin(), command.end());
        std::vector<std::byte> contents(capacity);
        int exit_code = 1;
        try
        {
            const auto timeout =
                capacity == inventory_limit ? inventory_timeout_ms : small_command_timeout_ms;
            auto invocation = request(args, timeout);
            invocation.private_response = contents;
            invocation.allow_empty_response = allow_empty;
            exit_code = platform::run_process(invocation);
        }
        catch (const std::runtime_error &)
        {
            fail("Cannot launch the operator-selected Perforce client");
        }

        const auto end = std::ranges::find(contents, std::byte{});
        const std::string_view response(reinterpret_cast<const char *>(contents.data()),
                                        static_cast<size_t>(end - contents.begin()));
        if (exit_code != 0 || invalid_utf8(response))
        {
            throw EvidenceError("Perforce " + command.front() +
                                " read failed, timed out or exceeded its response limit");
        }

        auto result = parse_response(response, keys, allow_empty);
        if (result.empty() && !allow_empty)
        {
            fail("Perforce returned no evidence for the selected scope");
        }

        return result;
    }

    void write(const std::vector<std::string> &command, unsigned timeout = small_command_timeout_ms,
               const fs::path &input = {}) const
    {
        std::vector<std::string> args{"-p", port, "-u", user, "-c", name};
        args.insert(args.end(), command.begin(), command.end());
        auto invocation = request(args, timeout);
        invocation.private_input = input;
        if (platform::run_process(invocation) != 0)
        {
            throw EvidenceError("Perforce " + command.front() + " failed or its result is unknown");
        }
    }

    Row one(const std::vector<std::string> &command, std::initializer_list<std::string_view> keys) const
    {
        auto rows = read(command, keys);
        if (rows.size() != 1)
        {
            fail("Perforce returned ambiguous client or mapping evidence");
        }

        return std::move(rows.front());
    }

    fs::path root;

    platform::ProcessRequest request(const std::vector<std::string> &arguments, unsigned timeout) const
    {
        return {exe,
                arguments,
                process,
                {},
                exe.parent_path(),
                std::chrono::milliseconds(timeout),
                {},
                platform::ProcessOutput::Discard};
    }

    fs::path exe;
    fs::path publication_file;
    std::string port, name, user, stream;
    platform::ProcessContext process;
};

struct Scope
{
    std::string client;
    std::string depot;
};

Scope scope(const Client &client, const fs::path &directory)
{
    auto relative = client.relative(directory);
    if (!relative.empty())
    {
        relative += '/';
    }

    return {"//" + client.name + '/' + relative, client.stream + '/' + relative};
}

void require_read_scope(const Client &client, const Scope &scope)
{
    const auto protections = client.read({"protects", scope.depot + "..."}, {"depotFile", "perm", "unmap"});
    bool covered = false;
    for (const auto &row : protections)
    {
        const auto path = field(row, "depotFile");
        const auto permission = field(row, "perm");
        if (path.starts_with('-') || row.contains("unmap") || permission.starts_with('='))
        {
            fail("Perforce scope has exclusionary protections");
        }

        if (path.ends_with("/...") && scope.depot.starts_with(path.substr(0, path.size() - 3)) &&
            (permission == "read" || permission == "open" || permission == "write" || permission == "admin" ||
             permission == "super"))
        {
            covered = true;
        }
    }

    if (!covered)
    {
        fail("Perforce requires provable read access to the complete source scope");
    }
}

Revisions synced(const Client &client, const Scope &scope, bool allow_empty = false)
{
    const auto rows = client.read(
        {"fstat", "-Rh", "-T", "depotFile,haveRev,headRev,headChange,headType", scope.client + "...#have"},
        {"depotFile", "haveRev", "headRev", "headChange", "headType"}, allow_empty, inventory_limit);
    Revisions have;
    for (const auto &row : rows)
    {
        const auto path = field(row, "depotFile");
        const auto revision = number(field(row, "haveRev"));
        const auto change = number(field(row, "headChange"));
        if (!path.starts_with(scope.depot) || revision != number(field(row, "headRev")) ||
            field(row, "headType").empty() ||
            !have.emplace(path, Revision{revision, change, std::string(field(row, "headType"))}).second)
        {
            fail("Perforce have evidence is out of scope or ambiguous");
        }
    }

    return have;
}

Revisions submitted(const Client &client, const Scope &scope, std::int64_t change, bool allow_empty = false)
{
    const auto rows = client.read({"files", "-e", scope.depot + "...@" + std::to_string(change)},
                                  {"depotFile", "rev", "change", "type"}, allow_empty, inventory_limit);
    Revisions expected;
    for (const auto &row : rows)
    {
        const auto path = field(row, "depotFile");
        if (!path.starts_with(scope.depot) || field(row, "type").empty() ||
            !expected
                 .emplace(path, Revision{number(field(row, "rev")), number(field(row, "change")),
                                         std::string(field(row, "type"))})
                 .second)
        {
            fail("Perforce returned inconsistent submitted file evidence");
        }
    }

    return expected;
}

bool dirty(const Client &client, const Scope &scope, const std::vector<std::string> &compare)
{
    const auto path = scope.client + "...";
    if (!client.read({"opened", path}, {"depotFile"}, true).empty() ||
        !client
             .read({"reconcile", "-n", "-a", "-I", path}, {"depotFile", "clientFile"}, true, inventory_limit)
             .empty())
    {
        return true;
    }

    if (compare.empty())
    {
        return false;
    }

    std::vector<std::string> args{"diff", "-se"};
    args.insert(args.end(), compare.begin(), compare.end());
    if (!client.read(args, {"depotFile", "clientFile"}, true, inventory_limit).empty())
    {
        return true;
    }

    args[1] = "-sd";
    return !client.read(args, {"depotFile", "clientFile"}, true, inventory_limit).empty();
}

bool dirty(const Client &client, const Scope &scope)
{
    return dirty(client, scope, {scope.client + "...#have"});
}

std::vector<std::string> non_engine_comparisons(const Scope &stream, const Scope &engine,
                                                const Revisions &have)
{
    std::set<std::string> paths;
    for (const auto &[name, _] : have)
    {
        if (name.starts_with(engine.depot))
        {
            continue;
        }

        const auto relative = std::string_view(name).substr(stream.depot.size());
        const auto separator = relative.find('/');
        const auto spec = separator == relative.npos ? std::string(relative)
                                                     : std::string(relative.substr(0, separator + 1)) + "...";
        paths.emplace(stream.client + spec + "#have");
    }

    return {paths.begin(), paths.end()};
}

std::optional<std::int64_t> code_change(const Client &client, const Scope &scope, std::int64_t change)
{
    std::vector<std::string> args{"changes", "-s", "submitted", "-m", "1"};
    const auto range = "@1," + std::to_string(change);
    for (const auto extension : code_extensions)
    {
        args.push_back(scope.depot + "..." + std::string(extension) + range);
    }

    std::optional<std::int64_t> latest;
    for (const auto &row : client.read(args, {"change", "status"}, true))
    {
        if (field(row, "status") != "submitted")
        {
            fail("Perforce returned an unsubmitted code change");
        }

        latest = std::max(latest.value_or(0), number(field(row, "change")));
    }

    return latest;
}

std::int64_t latest_have(const Revisions &have)
{
    return std::ranges::max_element(have, {}, [](const auto &row) { return row.second.change; })
        ->second.change;
}

bool ugs_configuration(const Revisions &have)
{
    return std::ranges::any_of(have, [](const auto &row) {
        const auto slash = row.first.rfind('/');
        return _stricmp(row.first.c_str() + slash + 1, "UnrealGameSync.ini") == 0;
    });
}

// UE 5.9 classifies changes before the consumer applies its local version-file mode.
bool has_unsupported_ugs_settings(const fs::path &path)
{
    const auto text = unreal_target_metadata::read(path);
    if (text.size() > small_output_limit || invalid_utf8(text) || text.find('\0') != text.npos)
    {
        fail("Cannot verify UnrealGameSync configuration");
    }

    std::istringstream file(text);
    std::string line;
    while (std::getline(file, line))
    {
        const auto begin = line.find_first_not_of(" \t\r");
        const auto equals = line.find('=');
        if (begin == line.npos || line[begin] == ';' || equals == line.npos)
        {
            continue;
        }

        auto key = line.substr(begin, equals - begin);
        std::erase_if(
            key, [](char character) { return character == '+' || character == ' ' || character == '\t'; });
        if (_stricmp(key.c_str(), "CodeFilter") == 0 || _stricmp(key.c_str(), "UEFNFilter") == 0)
        {
            return true;
        }

        if (_stricmp(key.c_str(), "VersionToLastCodeChange") == 0)
        {
            auto value = line.substr(equals + 1);
            std::erase_if(value, [](char character) {
                return character == ' ' || character == '\t' || character == '\r';
            });
            if (value != "1" && _stricmp(value.c_str(), "true") != 0)
            {
                return true;
            }
        }
    }

    if (!file.eof())
    {
        fail("Cannot read UnrealGameSync configuration");
    }

    return false;
}

bool digest(std::string_view text)
{
    return text.size() == 64 && text.find_first_not_of(lower_hex) == text.npos;
}

struct ImportManifest
{
    std::string bytes;
    std::string sha256;
};

ImportManifest load_import(const Client &client)
{
    const auto path = external_file(client.root, setting("DARKHEPHY_P4_IMPORT"));
    const auto pinned = setting("DARKHEPHY_P4_IMPORT_SHA256");
    const auto size = fs::file_size(path);
    if (!digest(pinned) || size == 0 || size >= inventory_limit)
    {
        fail("Perforce engine import evidence requires an operator-pinned SHA-256 and a bounded manifest");
    }

    std::ifstream file(path, std::ios::binary);
    std::string bytes(static_cast<size_t>(size), '\0');
    if (!file.read(bytes.data(), static_cast<std::streamsize>(size)) || file.peek() != EOF ||
        artifacts::sha256(bytes) != pinned)
    {
        fail("Perforce engine import manifest does not match the operator pin");
    }

    return {std::move(bytes), std::string(pinned)};
}

bool read_import_header(std::istream &lines, GitRevisionView expected_engine, std::string_view port,
                        std::string_view depot, std::int64_t change)
{
    std::string line;
    const auto require = [&](std::string_view value) {
        if (!std::getline(lines, line) || line != value)
        {
            fail("Perforce engine import manifest does not match the selected source");
        }
    };
    std::getline(lines, line);
    const bool multi_change = line == multi_change_import_schema;
    if (!multi_change && line != import_schema)
    {
        fail("Unsupported Perforce engine import manifest");
    }

    require(expected_engine.hex);
    require(port);
    require(depot);
    require(std::to_string(change));
    return multi_change;
}

struct ImportRow
{
    std::string_view relative;
    std::string_view hash;
    bool executable;
    std::int64_t submitted_at;
};

ImportRow read_import_row(std::string_view line, bool multi_change, std::int64_t change)
{
    const auto tab = line.find('\t');
    const auto hash = line.substr(0, tab);
    if (tab == line.npos || !digest(hash) || line.size() <= tab + 3 || line[tab + 2] != '\t' ||
        (line[tab + 1] != 'x' && line[tab + 1] != '-'))
    {
        fail("Invalid Perforce engine import manifest row");
    }

    auto relative = line.substr(tab + 3);
    auto submitted_at = change;
    if (multi_change)
    {
        const auto separator = relative.find('\t');
        if (separator == relative.npos)
        {
            fail("Missing Perforce engine import file changelist");
        }

        submitted_at = number(relative.substr(0, separator));
        if (submitted_at <= 0 || submitted_at > change)
        {
            fail("Perforce engine import file changelist is outside the attested snapshot");
        }

        relative.remove_prefix(separator + 1);
    }

    return {relative, hash, line[tab + 1] == 'x', submitted_at};
}

void check_import(const ImportManifest &manifest, const Client &client, const fs::path &root,
                  const Scope &engine, const Revisions &have, std::int64_t change,
                  GitRevisionView expected_engine, const fs::path &work = {},
                  const std::function<void()> &checkpoint = {})
{
    std::istringstream lines(manifest.bytes);
    const bool multi_change = read_import_header(lines, expected_engine, client.port, engine.depot, change);
    std::string line;
    constexpr auto mismatch =
        "Perforce engine import file inventory, revision or local content differs from attested evidence";
    std::string previous;
    size_t count = 0;
    while (std::getline(lines, line))
    {
        const auto [relative, hash, executable, submitted_at] = read_import_row(line, multi_change, change);
        const auto entry = have.find(engine.depot + std::string(relative));
        const auto local = root / "Engine" / from_utf8(relative);
        if (relative.empty() || invalid_utf8(relative) || relative <= previous || entry == have.end() ||
            entry->second.change != submitted_at || entry->second.number != 1 ||
            entry->second.type != (executable ? "binary+x" : "binary") ||
            !artifacts::contains_physical_path(root / "Engine", fs::canonical(local)))
        {
            fail(mismatch);
        }

        const auto target = work / "Engine" / from_utf8(relative);
        if (!work.empty())
        {
            fs::create_directories(target.parent_path());
            fs::copy_file(local, target);
        }

        const auto bytes = artifacts::measure(work.empty() ? local : target, checkpoint);
        if (bytes.sha256 != hash)
        {
            fail(mismatch);
        }

        previous = relative;
        ++count;
    }

    if (count != have.size())
    {
        fail("Perforce engine import manifest does not cover the complete synced Engine tree");
    }
}

std::int64_t verified_ugs_change(const Client &client, const fs::path &root, const Scope &stream,
                                 const Revisions &have, const std::vector<std::string> &compare,
                                 const Snapshot &project)
{
    const auto bound = setting("DARKHEPHY_P4_UGS_CHANGE");
    const auto change = bound.empty() ? latest_have(have) : number(bound);
    const auto latest = client.one(
        {"changes", "-s", "submitted", "-m", "1", stream.depot + "...@1," + std::to_string(change)},
        {"change", "status"});
    if (field(latest, "status") != "submitted" || number(field(latest, "change")) != change ||
        (project.change && *project.change > change) || have != submitted(client, stream, change) ||
        dirty(client, stream, compare))
    {
        fail("UGS requires a complete, clean submitted stream snapshot");
    }

    for (const auto &[path, revision] : have)
    {
        static_cast<void>(revision);
        const auto relative = from_utf8(std::string_view(path).substr(stream.depot.size()));
        if (_wcsicmp(relative.filename().c_str(), L"UnrealGameSync.ini") == 0 &&
            has_unsupported_ugs_settings(root / relative))
        {
            fail("UGS editor bundles require default code classification and code-based versioning");
        }
    }

    return change;
}

Revisions ugs_engine_files(const Client &client, const fs::path &root, const Scope &engine_scope,
                           const Revisions &have)
{
    client.check_mapping(root / "Engine/Build/Build.version");
    const auto first = have.lower_bound(engine_scope.depot);
    const auto last = std::find_if_not(
        first, have.end(), [&](const auto &entry) { return entry.first.starts_with(engine_scope.depot); });
    Revisions engine_have(first, last);
    if (engine_have.empty())
    {
        fail("UGS requires the complete pinned Engine import");
    }

    return engine_have;
}

bool valid_ugs_workspace(const Client &client, const fs::path &root, const fs::path &work)
{
    return fs::equivalent(root, client.root) &&
           (work.empty() || (!in_workspace(work) && fs::create_directory(work)));
}

constexpr std::string_view ugs_programs = "Engine/Source/Programs/UnrealGameSync";

std::string materialize_ugs_overlay(const fs::path &app_root, const Scope &app, const Revisions &files,
                                    const fs::path &work, const std::function<void()> &checkpoint)
{
    std::string approved;
    const auto pin = setting("DARKHEPHY_P4_UGS_SOURCE_SHA256");
    if (!digest(pin))
    {
        fail("Studio UGS source requires an operator-pinned overlay digest");
    }

    for (const auto &[path, revision] : files)
    {
        const auto relative = std::string_view(path).substr(app.depot.size());
        const auto local = app_root / from_utf8(relative);
        if (!unambiguous_relative_path(relative) ||
            (revision.type != "binary" && revision.type != "binary+x") ||
            !artifacts::contains_physical_path(app_root, fs::canonical(local)))
        {
            fail("Studio UGS overlay must contain byte-preserving files inside its approved root");
        }

        const auto file = artifacts::measure(local, checkpoint);
        if (!work.empty())
        {
            const auto target = work / from_utf8(ugs_programs) / from_utf8(relative);
            fs::create_directories(target.parent_path());
            if (fs::exists(target))
            {
                fs::permissions(target, fs::perms::owner_write, fs::perm_options::add);
                fs::remove(target);
            }

            if (artifacts::copy_verified_file(local, target, checkpoint) != file)
            {
                fail("Studio UGS overlay changed during materialization");
            }
        }

        approved += file.sha256 + '\t' + std::string(relative) + '\n';
    }

    if (artifacts::sha256(approved) != pin)
    {
        fail("Studio UGS overlay does not match the operator pin");
    }

    return approved;
}
#endif
} // namespace

bool perforce_selected(const fs::path &path, bool git_detected, bool permit_external_git)
{
    const auto binding = setting(source_binding);
    if (!binding.empty() && binding != "perforce" && binding != "git" && binding != "directory")
    {
        throw std::runtime_error("DARKHEPHY_SOURCE must select perforce, git or directory");
    }

    const auto mapped = in_workspace(path);
    if (binding.empty() && mapped && git_detected)
    {
        throw std::runtime_error("Both Git and Perforce were detected. Set the operator source binding");
    }

    return binding == "perforce" ? mapped || !git_detected || !permit_external_git
                                 : binding.empty() && mapped;
}

Snapshot inspect_perforce_project(const fs::path &project)
{
#ifdef _WIN32
    try
    {
        if (!in_workspace(project))
        {
            fail("Project is outside the operator-selected Perforce root");
        }

        const Client client;
        client.check_mapping(project);
        const auto project_scope = scope(client, project.parent_path());
        require_read_scope(client, project_scope);
        const auto have = synced(client, project_scope);
        if (!have.contains(client.stream + "/" + client.relative(project)))
        {
            fail("Project descriptor is absent from the Perforce have list");
        }

        const auto change_setting = setting("DARKHEPHY_P4_PROJECT_CHANGE");
        const auto change = change_setting.empty() ? latest_have(have) : number(change_setting);
        if (!change_setting.empty())
        {
            const auto relevant = client.one({"changes", "-s", "submitted", "-m", "1",
                                              project_scope.depot + "...@1," + std::to_string(change)},
                                             {"change", "status"});
            if (field(relevant, "status") != "submitted" || number(field(relevant, "change")) != change)
            {
                fail("Operator changelist did not submit source in the selected Perforce project scope");
            }
        }

        const auto expected = submitted(client, project_scope, change);
        const bool customized_ugs = ugs_configuration(have);
        const auto code = customized_ugs ? std::nullopt : code_change(client, project_scope, change);
        const auto modified = dirty(client, project_scope);
        if (synced(client, project_scope) != have)
        {
            fail("Perforce have list changed during inspection");
        }

        auto result = qualify_snapshot(have, expected, change, code, modified);
        if (result.state == State::Verified && customized_ugs)
        {
            result.diagnostic =
                "Project declares UnrealGameSync configuration. Code changelist is unverified";
        }

        return result;
    }
    catch (const fs::filesystem_error &)
    {
        return {.diagnostic = "Cannot verify Perforce workspace paths"};
    }
    catch (const EvidenceError &error)
    {
        return {.diagnostic = error.what()};
    }
    catch (const std::exception &)
    {
        return {.diagnostic = "Perforce returned incomplete client or file evidence"};
    }
#else
    static_cast<void>(project);
    return {.diagnostic = "Perforce source inspection requires a Windows worker"};
#endif
}

std::optional<EngineImport> inspect_perforce_engine(const fs::path &root, GitRevisionView expected_engine)
{
#ifdef _WIN32
    try
    {
        if (!in_workspace(root))
        {
            fail("Engine is outside the operator-selected Perforce root");
        }

        const Client client;
        const auto manifest = load_import(client);
        client.check_mapping(root / "Engine/Build/Build.version");
        const auto engine = scope(client, root / "Engine");
        require_read_scope(client, engine);
        const auto have = synced(client, engine);
        const auto change = latest_have(have);
        const auto evidence =
            qualify_snapshot(have, submitted(client, engine, change), change, {}, dirty(client, engine));
        if (evidence.state != State::Verified)
        {
            fail("Perforce engine requires a complete, clean submitted Engine snapshot");
        }

        check_import(manifest, client, root, engine, have, change, expected_engine);
        if (synced(client, engine) != have || dirty(client, engine))
        {
            fail("Perforce engine snapshot changed during attestation");
        }

        return EngineImport{std::string(expected_engine.hex), change, manifest.sha256};
    }
    catch (const EvidenceError &)
    {
        throw;
    }
    catch (const std::exception &)
    {
        // The paths and responses in this operation can contain private server and engine data.
        fail(
            "Perforce engine source is unverified. Check the clean sync and external pinned import evidence");
    }
#else
    static_cast<void>(root);
    static_cast<void>(expected_engine);
    throw std::runtime_error("Perforce engine source inspection requires a Windows worker");
#endif
}

EditorSource inspect_ugs_source(const fs::path &project, const fs::path &root,
                                GitRevisionView expected_engine)
{
#ifdef _WIN32
    try
    {
        const Client client;
        if (!fs::equivalent(client.root, root) || !in_workspace(project))
        {
            fail("UGS requires the engine and project in one verified Perforce stream root");
        }

        const auto stream = scope(client, root);
        require_read_scope(client, stream);
        const auto have = synced(client, stream);
        if (have.empty())
        {
            fail("UGS requires a complete synced stream");
        }

        const auto project_evidence = inspect_perforce_project(project);
        if (project_evidence.state != State::Verified)
        {
            fail("UGS requires a verified synced project");
        }

        const auto engine_scope = scope(client, root / "Engine");
        const auto compare = non_engine_comparisons(stream, engine_scope, have);
        const auto change = verified_ugs_change(client, root, stream, have, compare, project_evidence);

        const auto engine_have = ugs_engine_files(client, root, engine_scope, have);
        const auto engine_change = latest_have(engine_have);
        const auto manifest = load_import(client);
        const EngineImport engine{std::string(expected_engine.hex), engine_change, manifest.sha256};
        const auto code = code_change(client, stream, change);
        if (!code || *code > change || *code <= 0 || synced(client, stream) != have ||
            dirty(client, stream, compare))
        {
            fail("UGS stream or engine identity is incomplete or changed during inspection");
        }

        check_import(manifest, client, root, engine_scope, engine_have, engine_change, expected_engine);

        std::string inputs;
        for (const auto &[path, revision] : have)
        {
            const auto local = from_utf8(path);
            const auto extension = local.extension().wstring();
            const bool asset =
                _wcsicmp(extension.c_str(), L".uasset") == 0 || _wcsicmp(extension.c_str(), L".umap") == 0;
            const bool config = _wcsicmp(local.filename().c_str(), L"UnrealGameSync.ini") == 0;
            if (!asset && !config)
            {
                inputs += path + '\t' + std::to_string(revision.number) + '\n';
            }
        }

        return {change, *code, client.stream, project_evidence, engine, artifacts::sha256(inputs)};
    }
    catch (const EvidenceError &)
    {
        throw;
    }
    catch (const std::exception &)
    {
        fail("Cannot verify the Perforce stream for a UGS editor bundle");
    }
#else
    static_cast<void>(project);
    static_cast<void>(root);
    static_cast<void>(expected_engine);
    throw std::runtime_error("UGS editor bundles require a Windows Perforce worker");
#endif
}

UgsApplicationSource materialize_ugs_application([[maybe_unused]] const fs::path &root,
                                                 [[maybe_unused]] GitRevisionView expected_engine,
                                                 [[maybe_unused]] const fs::path &work,
                                                 [[maybe_unused]] const std::function<void()> &checkpoint)
{
#ifdef _WIN32
    const Client client;
    if (!valid_ugs_workspace(client, root, work))
    {
        fail("UGS application requires its pinned Perforce root and fresh external scratch");
    }

    const auto selected = setting("DARKHEPHY_P4_UGS_SOURCE");
    const bool stock = selected == "stock";
    if (!stock && (!valid_component(selected) || _stricmp(std::string(selected).c_str(), "Engine") == 0))
    {
        fail("Select stock or a reviewed top-level studio UGS overlay");
    }

    const auto engine = scope(client, root / "Engine");
    require_read_scope(client, engine);
    const auto have = synced(client, engine);
    const auto engine_change = latest_have(have);
    if (have != submitted(client, engine, engine_change) || dirty(client, engine, {}))
    {
        fail("UGS application requires a clean, complete pinned Engine import");
    }

    const auto manifest = load_import(client);
    check_import(manifest, client, root, engine, have, engine_change, expected_engine, work, checkpoint);
    const auto app_root = root / from_utf8(stock ? ugs_programs : selected);
    const auto app = scope(client, app_root);
    require_read_scope(client, app);
    const auto files = synced(client, app, !stock);
    const auto change =
        stock ? latest_have(files)
              : number(field(
                    client.one({"changes", "-s", "submitted", "-m", "1", app.depot + "..."}, {"change"}),
                    "change"));
    if (files != submitted(client, app, change, !stock) || dirty(client, app))
    {
        fail("UGS application source differs from its submitted snapshot");
    }

    const auto approved =
        stock ? std::string{} : materialize_ugs_overlay(app_root, app, files, work, checkpoint);
    if (synced(client, engine) != have || synced(client, app, !stock) != files || dirty(client, app))
    {
        fail("UGS application snapshot changed during materialization");
    }

    return {change, client.stream,
            artifacts::sha256(manifest.sha256 + approved + "win-x64/ReleaseAutoUpdate/v1"),
            artifacts::sha256(client.port + client.stream)};
#else
    throw std::runtime_error("UGS application updates require Windows x64");
#endif
}

void validate_archive_publication_grant(std::string_view path, const fs::path &output)
{
    const auto root = from_utf8(setting("DARKHEPHY_P4_PUBLISH_ROOT"));
    if (!artifacts::valid_depot_path(path) || path != setting("DARKHEPHY_P4_PUBLISH_PATH") ||
        !path.ends_with(".zip") || !root.is_absolute() || !fs::is_directory(root))
    {
        throw std::invalid_argument("Operator grant does not authorize this exact Perforce ZIP and client");
    }

    const auto physical = fs::canonical(root);
    const auto resolved = fs::weakly_canonical(output);
    if (in_workspace(resolved) || artifacts::contains_physical_path(physical, resolved) ||
        artifacts::contains_physical_path(resolved, physical))
    {
        throw std::invalid_argument(
            "Publisher client, source client and output require separate directories");
    }
}

#ifdef _WIN32
namespace
{
constexpr unsigned archive_timeout_ms = 4 * 60 * 60 * 1000u;
constexpr std::string_view marker = "darkhephy-archive-v1";

struct Head
{
    std::int64_t revision;
    std::int64_t change;
    bool operator==(const Head &) const = default;
};

std::optional<Head> archive_head(const Client &client, const std::string &path)
{
    const auto rows = client.read({"fstat", "-T", "depotFile,headRev,headChange,headAction", path},
                                  {"depotFile", "headRev", "headChange", "headAction"}, true);
    if (rows.empty())
    {
        return {};
    }

    const auto &row = rows.front();
    if (rows.size() == 1 && field(row, "depotFile") == path && !row.contains("headRev") &&
        !row.contains("headChange") && !row.contains("headAction"))
    {
        // fstat also reports a mapped file opened for its first add.
        return {};
    }

    const auto action = field(row, "headAction");
    if (rows.size() != 1 || field(row, "depotFile") != path || action == "delete" ||
        action == "move/delete" || action == "purge")
    {
        fail("Perforce ZIP HEAD is ambiguous, deleted or purged");
    }

    return Head{number(field(row, "headRev")), number(field(row, "headChange"))};
}

struct ArchiveEvidence
{
    artifacts::ArchiveVersion version;
    artifacts::FileEvidence file;
    bool operator==(const ArchiveEvidence &) const = default;
};

std::string description(const ArchiveEvidence &evidence)
{
    const auto &v = evidence.version;
    const auto &file = evidence.file;
    return "[CL " + std::to_string(v.code_change) + "] " + std::string(marker) + " " +
           std::to_string(v.project_change.value_or(0)) + " " + v.channel_sha256 + " " + v.inputs_sha256 +
           " " + file.sha256 + " " + std::to_string(file.bytes);
}

std::optional<ArchiveEvidence> parse_archive_description(std::string_view desc)
{
    std::istringstream line{std::string(desc)};
    std::string cl, code, tag, project, channel, inputs, sha, size, extra;
    if (!(line >> cl >> code >> tag >> project >> channel >> inputs >> sha >> size) || line >> extra ||
        cl != "[CL" || !code.ends_with(']') || tag != marker || !digest(channel) || !digest(inputs) ||
        !digest(sha))
    {
        return {};
    }

    code.pop_back();
    return ArchiveEvidence{
        {number(code), project == "0" ? std::nullopt : std::optional(number(project)), channel, inputs},
        {static_cast<std::uint64_t>(number(size)), sha}};
}

std::optional<ArchiveEvidence> committed(const Client &client, const std::string &path, Head head)
{
    const auto row =
        client.one({"describe", "-s", std::to_string(head.change)},
                   {"change", "status", "user", "client", "desc", "depotFile0", "depotFile1", "rev0"});
    if (field(row, "status") != "submitted" || number(field(row, "change")) != head.change ||
        field(row, "user") != client.user || field(row, "client") != client.name ||
        field(row, "depotFile0") != path || row.contains("depotFile1") ||
        number(field(row, "rev0")) != head.revision)
    {
        return {};
    }

    return parse_archive_description(field(row, "desc"));
}

artifacts::FileEvidence read_archive(const Client &client, const std::string &path, Head head,
                                     const fs::path &scratch, const std::function<void()> &checkpoint)
{
    const auto copy = scratch / "readback.zip";
    client.write({"print", "-q", "-o", generic(copy), path + "#" + std::to_string(head.revision)},
                 archive_timeout_ms);
    const auto file = artifacts::measure(copy, checkpoint);
    fs::remove(copy);
    return file;
}

std::string publication_receipt(const std::string &path, Head head, const ArchiveEvidence &evidence,
                                bool reused)
{
    const auto project = evidence.version.project_change;
    return "{\"schema\":1,\"provider\":\"perforce\",\"depot_path\":" + artifacts::json_string(path) +
           ",\"revision\":" + std::to_string(head.revision) +
           ",\"submit_changelist\":" + std::to_string(head.change) +
           (project ? ",\"editor_code_changelist\":" : ",\"ugs_source_changelist\":") +
           std::to_string(evidence.version.code_change) +
           ",\"project_changelist\":" + (project ? std::to_string(*project) : "null") +
           ",\"channel_sha256\":" + artifacts::json_string(evidence.version.channel_sha256) +
           ",\"inputs_sha256\":" + artifacts::json_string(evidence.version.inputs_sha256) +
           ",\"sha256\":" + artifacts::json_string(evidence.file.sha256) +
           ",\"bytes\":" + std::to_string(evidence.file.bytes) +
           ",\"reused\":" + (reused ? "true" : "false") + "}\n";
}

std::unique_ptr<platform::ExclusiveFileLock> lock_publisher(const fs::path &root)
{
    std::error_code error;
    auto lock = platform::ExclusiveFileLock::try_open(root / ".darkhephy-publisher.lock", error);
    if (!lock)
    {
        fail("Perforce publisher client is already in use");
    }

    return lock;
}

std::string_view description_line(std::string_view text)
{
    while (text.ends_with('\n') || text.ends_with('\r'))
    {
        text.remove_suffix(1);
    }

    return text;
}

std::string find_pending(const Client &client, const std::string &desc)
{
    const auto changes = client.read({"changes", "-s", "pending", "-c", client.name, "-u", client.user, "-l"},
                                     {"change", "desc", "client", "user", "status"}, true);
    std::string result;
    for (const auto &row : changes)
    {
        if (field(row, "client") == client.name && field(row, "user") == client.user &&
            field(row, "status") == "pending" && description_line(field(row, "desc")) == desc)
        {
            if (!result.empty())
            {
                fail("More than one pending Perforce changelist matches this upload");
            }

            result = std::to_string(number(field(row, "change")));
        }
    }

    return result;
}

std::string open_pending(const Client &client, const std::string &desc, const fs::path &scratch)
{
    auto pending = find_pending(client, desc);
    if (!pending.empty())
    {
        return pending;
    }

    const auto input = scratch / "change.form";
    std::ofstream form(input, std::ios::binary);
    form.exceptions(std::ios::badbit | std::ios::failbit);
    form << "Change: new\nClient: " << client.name << "\nUser: " << client.user << "\nDescription:\n\t"
         << desc << "\nFiles:\n";
    form.close();
    client.write({"change", "-i"}, small_command_timeout_ms, input);
    fs::remove(input);
    pending = find_pending(client, desc);
    if (pending.empty())
    {
        fail("Cannot identify the newly created Perforce publication changelist");
    }

    return pending;
}

struct PendingArchive
{
    std::string change;
    ArchiveEvidence evidence;
};

PendingArchive prepare_submit(const Client &client, const std::string &path, const fs::path &local,
                              const artifacts::ZipExport &archive, const std::optional<Head> &head,
                              const ArchiveEvidence &candidate, const fs::path &scratch,
                              const std::function<void()> &checkpoint)
{
    auto open = client.read({"opened"}, {"depotFile", "action", "change", "rev"}, true);
    if (open.empty())
    {
        if (fs::exists(local))
        {
            fs::permissions(local, fs::perms::owner_write, fs::perm_options::add);
            fs::remove(local);
        }

        if (artifacts::copy_verified_file(archive.path, local, checkpoint) != archive.archive)
        {
            fail("Archive changed while staging the Perforce upload");
        }

        const auto pending = open_pending(client, description(candidate), scratch);
        if (head)
        {
            client.write({"sync", "-k", path + "#" + std::to_string(head->revision)});
            client.write({"edit", "-c", pending, "-t", "binary+Fl", path});
        }
        else
        {
            client.write({"add", "-c", pending, "-t", "binary+Fl", generic(local)});
        }

        open = client.read({"opened"}, {"depotFile", "action", "change", "rev"});
        if (open.empty())
        {
            fail("Perforce archive was not opened in the numbered publication change");
        }
    }

    const auto &file = open.front();
    if (open.size() != 1 || field(file, "depotFile") != path || field(file, "change") == "default" ||
        field(file, "action") != (head ? "edit" : "add") ||
        (head && number(field(file, "rev")) != head->revision))
    {
        fail("Publisher client contains an unrecognized or stale pending file");
    }

    const std::string pending(field(file, "change"));
    const auto row = client.one({"change", "-o", pending}, {"Status", "Description", "User", "Client"});
    const auto evidence = parse_archive_description(field(row, "Description"));
    if (!evidence || field(row, "Status") != "pending" || field(row, "User") != client.user ||
        field(row, "Client") != client.name ||
        candidate.version.code_change != evidence->version.code_change ||
        artifacts::archive_update(candidate.version, evidence->version) !=
            artifacts::EditorArchiveDecision::Reuse ||
        artifacts::measure(local, checkpoint) != evidence->file ||
        client.read({"opened", "-c", pending}, {"depotFile"}).size() != 1)
    {
        fail("Perforce pending change does not belong to this exact upload");
    }

    return {pending, *evidence};
}
} // namespace
#endif

std::string publish_archive(std::string_view depot_path, const artifacts::ZipExport &archive,
                            const artifacts::ArchiveVersion &version, const fs::path &scratch,
                            const std::function<void()> &checkpoint)
{
#ifdef _WIN32
    validate_archive_publication_grant(depot_path, scratch);
    const Client client(depot_path);
    const auto lock = lock_publisher(client.root);
    const std::string path(depot_path);
    const auto &local = client.publication_file;
    if (archive.path.filename() != local.filename() ||
        artifacts::measure(archive.path, checkpoint) != archive.archive || !fs::create_directory(scratch))
    {
        fail("Perforce ZIP, mapped file or isolated scratch does not match the grant");
    }

    const auto head = archive_head(client, path);
    if (head)
    {
        const auto prior = committed(client, path, *head);
        const auto bytes = read_archive(client, path, *head, scratch, checkpoint);
        if (prior)
        {
            if (bytes != prior->file)
            {
                fail("Perforce readback differs from trusted submission evidence");
            }

            if (artifacts::archive_update(version, prior->version) == artifacts::EditorArchiveDecision::Reuse)
            {
                return publication_receipt(path, *head, *prior, true);
            }
        }
        else
        {
            const auto prefix = std::to_string(head->revision) + ":" + bytes.sha256 + ":";
            const auto grant = setting("DARKHEPHY_P4_PUBLISH_MIGRATION");
            if (!grant.starts_with(prefix))
            {
                fail("Legacy archive requires an exact revision and digest in the operator migration grant");
            }

            const auto reviewed = grant.substr(prefix.size());
            if (reviewed == "placeholder" && version.project_change)
            {
                const auto row = client.one({"describe", "-s", std::to_string(head->change)}, {"desc"});
                const auto description = field(row, "desc");
                if (description.starts_with("[CL") || description.find(marker) != std::string::npos)
                {
                    fail("A versioned Editor head cannot migrate as a placeholder");
                }
            }
            else if (version.code_change <= number(reviewed))
            {
                fail("Legacy archive migration requires a reviewed earlier code CL");
            }
        }
    }

    fs::create_directories(local.parent_path());
    const ArchiveEvidence evidence{version, archive.archive};
    const auto pending = prepare_submit(client, path, local, archive, head, evidence, scratch, checkpoint);
    if (archive_head(client, path) != head)
    {
        fail("Perforce ZIP HEAD changed while staging the submit");
    }

    try
    {
        client.write({"submit", "-c", pending.change}, archive_timeout_ms);
    }
    catch (const std::runtime_error &)
    {
        // The client response can be lost after the server commits the change.
    }

    const auto submitted = archive_head(client, path);
    if (!submitted || submitted == head)
    {
        fail("Perforce submit did not advance the depot revision. Check the dedicated client before "
             "retrying.");
    }

    if (committed(client, path, *submitted) != pending.evidence)
    {
        fail("Perforce submit advanced the head but its version evidence differs from this upload");
    }

    if (read_archive(client, path, *submitted, scratch, checkpoint) != pending.evidence.file)
    {
        fail("Perforce submitted archive does not match the staged bytes");
    }

    return publication_receipt(path, *submitted, pending.evidence, false);
#else
    (void)depot_path;
    (void)archive;
    (void)version;
    (void)scratch;
    (void)checkpoint;
    throw std::runtime_error("Perforce publication requires Windows x64");
#endif
}
} // namespace dh::source_control
