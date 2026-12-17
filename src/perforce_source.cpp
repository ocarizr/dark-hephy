#include "perforce_source.hpp"
#include "artifacts.hpp"
#include "paths.hpp"
#include "unreal_detail.hpp"
#include "unreal_target_metadata.hpp"
#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <fstream>
#include <ranges>
#include <set>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#define NOMINMAX
#include <Windows.h>
#endif

namespace dh::source_control
{
namespace fs = std::filesystem;

std::optional<std::string> Snapshot::revision() const
{
    return state == State::Verified && change ? std::optional(std::to_string(*change)) : std::nullopt;
}

Snapshot qualify_snapshot(const Revisions &have, const Revisions &expected, std::int64_t change,
                          std::optional<std::int64_t> code_change, bool modified)
{
    if (have.empty() || have != expected || change <= 0 ||
        (code_change && (*code_change <= 0 || *code_change > change)) ||
        std::ranges::any_of(have, [change](const auto &row) {
            const auto &revision = row.second;
            return revision.number <= 0 || revision.change <= 0 || revision.change > change;
        }))
    {
        return {.state = State::Inconsistent,
                .diagnostic = "Perforce have revisions do not match a complete submitted snapshot"};
    }

    if (modified)
    {
        return {.state = State::Modified,
                .change = change,
                .code_change = code_change,
                .diagnostic = "Perforce scope contains opened files or local differences"};
    }

    return {.state = State::Verified, .change = change, .code_change = code_change};
}

std::string_view state_name(State state)
{
    switch (state)
    {
    case State::Verified:
        return "verified";
    case State::Modified:
        return "modified";
    case State::Inconsistent:
        return "inconsistent";
    case State::Unavailable:
        return "unavailable";
    }

    throw std::invalid_argument("Unknown source snapshot state");
}

namespace
{
constexpr auto source_binding = "DARKHEPHY_SOURCE";
constexpr auto workspace_setting = "DARKHEPHY_P4_ROOT";

std::string_view setting(const char *name)
{
    const auto *value = std::getenv(name);
    return value ? value : "";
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
constexpr auto engine_commit = "3eff67728f3af055923319b71972e86b39cc77bd";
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

std::string decode(std::string_view raw)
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
            character = raw[++index];
            if (character != '\\' && character != '"' && character != '/')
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
           (key.starts_with("View") && std::ranges::find(keys, "View0") != keys.end());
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
                selected.emplace(key, decode(value));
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

class Client
{
  public:
    Client()
        : root(fs::canonical(from_utf8(setting(workspace_setting)))),
          exe(external_file(root, setting("DARKHEPHY_P4_EXE"))), port(setting("P4PORT")),
          name(setting("P4CLIENT")), user(setting("P4USER"))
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

        const auto tickets = external_file(root, setting("P4TICKETS"));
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
        const auto spec = one({"client", "-o", name},
                              {"Client", "Root", "Host", "Stream", "AltRoots0", "StreamAtChange", "View0"});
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
            exit_code = unreal_detail::launch(exe, args, process, {}, timeout, exe.parent_path(), {},
                                              unreal_detail::ProcessOutput::Discard, contents, allow_empty);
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
    fs::path exe;
    std::string port, name, user, stream;
    UnrealProcessContext process;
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

Revisions synced(const Client &client, const Scope &scope)
{
    const auto rows = client.read(
        {"fstat", "-Rh", "-T", "depotFile,haveRev,headRev,headChange,headType", scope.client + "...#have"},
        {"depotFile", "haveRev", "headRev", "headChange", "headType"}, false, inventory_limit);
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

Revisions submitted(const Client &client, const Scope &scope, std::int64_t change)
{
    const auto rows = client.read({"files", "-e", scope.depot + "...@" + std::to_string(change)},
                                  {"depotFile", "rev", "change", "type"}, false, inventory_limit);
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

void check_import(const ImportManifest &manifest, const Client &client, const fs::path &root,
                  const Scope &engine, const Revisions &have, std::int64_t change)
{
    std::istringstream lines(manifest.bytes);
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

    require(engine_commit);
    require(client.port);
    require(engine.depot);
    require(std::to_string(change));
    std::string previous;
    size_t count = 0;
    while (std::getline(lines, line))
    {
        const auto tab = line.find('\t');
        const auto hash = std::string_view(line).substr(0, tab);
        if (tab == line.npos || !digest(hash) || line.size() <= tab + 3 || line[tab + 2] != '\t' ||
            (line[tab + 1] != 'x' && line[tab + 1] != '-'))
        {
            fail("Invalid Perforce engine import manifest row");
        }

        auto relative = std::string_view(line).substr(tab + 3);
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

        const auto entry = have.find(engine.depot + std::string(relative));
        const auto local = root / "Engine" / from_utf8(relative);
        if (relative.empty() || invalid_utf8(relative) || relative <= previous || entry == have.end() ||
            entry->second.change != submitted_at || entry->second.number != 1 ||
            entry->second.type != (line[tab + 1] == 'x' ? "binary+x" : "binary") ||
            !artifacts::contains_physical_path(root / "Engine", fs::canonical(local)) ||
            artifacts::measure(local).sha256 != hash)
        {
            fail("Perforce engine import file inventory, revision or local content differs from attested "
                 "evidence");
        }

        previous = relative;
        ++count;
    }

    if (count != have.size())
    {
        fail("Perforce engine import manifest does not cover the complete synced Engine tree");
    }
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

std::optional<EngineImport> inspect_perforce_engine(const fs::path &root)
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

        check_import(manifest, client, root, engine, have, change);
        if (synced(client, engine) != have || dirty(client, engine))
        {
            fail("Perforce engine snapshot changed during attestation");
        }

        return EngineImport{engine_commit, change, manifest.sha256};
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
    throw std::runtime_error("Perforce engine source inspection requires a Windows worker");
#endif
}

EditorSource inspect_ugs_source(const fs::path &project, const fs::path &root)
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
        const auto bound = setting("DARKHEPHY_P4_UGS_CHANGE");
        const auto change = bound.empty() ? latest_have(have) : number(bound);
        const auto latest = client.one(
            {"changes", "-s", "submitted", "-m", "1", stream.depot + "...@1," + std::to_string(change)},
            {"change", "status"});
        if (field(latest, "status") != "submitted" || number(field(latest, "change")) != change ||
            (project_evidence.change && *project_evidence.change > change) ||
            have != submitted(client, stream, change) || dirty(client, stream, compare))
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

        client.check_mapping(root / "Engine/Build/Build.version");
        Revisions engine_have;
        for (auto entry = have.lower_bound(engine_scope.depot);
             entry != have.end() && entry->first.starts_with(engine_scope.depot); ++entry)
        {
            engine_have.insert(*entry);
        }

        if (engine_have.empty())
        {
            fail("UGS requires the complete pinned Engine import");
        }

        const auto engine_change = latest_have(engine_have);
        const auto manifest = load_import(client);
        const EngineImport engine{engine_commit, engine_change, manifest.sha256};
        const auto code = code_change(client, stream, change);
        if (!code || *code > change || *code <= 0 || synced(client, stream) != have ||
            dirty(client, stream, compare))
        {
            fail("UGS stream or engine identity is incomplete or changed during inspection");
        }

        // The complete pinned Engine inventory verifies its tracked files directly.
        check_import(manifest, client, root, engine_scope, engine_have, engine_change);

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
    throw std::runtime_error("UGS editor bundles require a Windows Perforce worker");
#endif
}
} // namespace dh::source_control
