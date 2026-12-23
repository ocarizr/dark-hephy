#include "provider_detail.hpp"

namespace dh::source_control
{
namespace fs = std::filesystem;

namespace detail
{
[[noreturn]] void fail(const char *reason)
{
    throw EvidenceError(reason);
}

bool digest(std::string_view text)
{
    return text.size() == 64 && text.find_first_not_of(lower_hex) == text.npos;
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

        auto parsed = json::json_fields(text.substr(0, end));
        const auto *row_result = parsed.value_if();
        if (!row_result)
        {
            fail("Malformed tagged Perforce read response");
        }

        const auto &row = *row_result;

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

static void validate_endpoint(const std::string &port)
{
    const auto address = port.starts_with("ssl:") || port.starts_with("tcp:")     ? port.substr(4)
                         : port.starts_with("ssl4:") || port.starts_with("tcp4:") ? port.substr(5)
                                                                                  : port;
    const auto separator = address.rfind(':');
    const auto host = address.substr(0, separator);
    const bool valid_port = separator != address.npos && separator > 0 &&
                            address.find_first_not_of(endpoint_characters) == address.npos &&
                            number(address.substr(separator + 1)) <= 65535;
    const bool local = host == "127.0.0.1" || host == "[::1]" || host == "localhost";
    if (!valid_port || (address.front() != '[' && address.find(':') != separator) ||
        (!ssl_endpoint(port) && !local))
    {
        fail("Perforce requires an operator-selected TCP endpoint, executable, user and client");
    }
}

void Client::validate_connection() const
{
    if (exe.extension() != ".exe" || !valid_component(name) || !valid_component(user))
    {
        fail("Perforce requires an operator-selected TCP endpoint, executable, user and client");
    }

    validate_endpoint(port);
}

void Client::configure_process(std::string_view destination)
{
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
}

bool Client::matches_client(const Row &info, const Row &spec) const
{
    return field(info, "clientName") == name && field(spec, "Client") == name &&
           field(info, "caseHandling") == "insensitive";
}

void Client::validate_source(const Row &info, const Row &spec)
{
    stream = field(spec, "Stream");
    const auto view = stream + "/... //" + name + "/...";
    if (!matches_client(info, spec) || !stream.starts_with("//") ||
        !valid_scope(std::string_view(stream).substr(2)) || field(spec, "View0") != view ||
        std::ranges::any_of(
            spec, [](const auto &item) { return item.first.starts_with("View") && item.first != "View0"; }) ||
        spec.contains("AltRoots0") || spec.contains("StreamAtChange") ||
        (!field(spec, "Host").empty() &&
         _stricmp(spec.at("Host").c_str(), info.at("clientHost").c_str()) != 0) ||
        !fs::equivalent(root, from_utf8(field(info, "clientRoot"))) ||
        !fs::equivalent(root, from_utf8(field(spec, "Root"))))
    {
        fail("Perforce client root, host, stream or view does not match the supported binding");
    }
}

void Client::validate_publisher_identity(const Row &info, const Row &spec) const
{
    if (!matches_client(info, spec) || field(spec, "Owner") != user || field(spec, "Host").empty() ||
        _stricmp(spec.at("Host").c_str(), std::string(field(info, "clientHost")).c_str()) != 0 ||
        !field(spec, "Options").starts_with("noallwrite") ||
        field(spec, "Options").find(" locked ") == std::string::npos || spec.contains("AltRoots0") ||
        spec.contains("StreamAtChange"))
    {
        fail("Publisher client must be locked, host-bound and mapped to the single granted archive");
    }
}

void Client::validate_publisher(const Row &info, const Row &spec, std::string_view destination)
{
    stream = field(spec, "Stream");
    const auto prefix = stream + "/";
    if (!stream.empty() && (!stream.starts_with("//") || !valid_scope(std::string_view(stream).substr(2)) ||
                            !destination.starts_with(prefix)))
    {
        fail("Publisher stream does not contain the granted archive");
    }

    const auto relative =
        stream.empty() ? destination.substr(destination.rfind('/') + 1) : destination.substr(prefix.size());
    const auto mapping = "//" + name + "/" + std::string(relative);
    const auto view = field(spec, "View0");
    const bool exact = view == std::string(destination) + " " + mapping;
    const bool complete_stream = !stream.empty() && view == prefix + "... //" + name + "/...";
    const auto limit = field(spec, "LimitView0");
    const bool limited = limit == destination || limit == mapping;

    validate_publisher_identity(info, spec);
    const auto valid_view = [&](const auto &item) {
        return (item.first.starts_with("View") && item.first != "View0") ||
               (item.first.starts_with("LimitView") && item.first != "LimitView0");
    };
    if ((!exact && !complete_stream) || (!limit.empty() && !limited) ||
        std::ranges::any_of(spec, valid_view) ||
        !fs::equivalent(root, from_utf8(field(info, "clientRoot"))) ||
        !fs::equivalent(root, from_utf8(field(spec, "Root"))))
    {
        fail("Publisher client must be locked, host-bound and mapped to the single granted archive");
    }

    validate_publisher_permissions(destination, limited);
    validate_publisher_mapping(destination, mapping, relative);
}

void Client::validate_publisher_permissions(std::string_view destination, bool limited) const
{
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
            fail("Publisher identity has mutable Perforce access outside the reviewed exact archives");
        }
    }
}

void Client::validate_publisher_mapping(std::string_view destination, const std::string &mapping,
                                        std::string_view relative)
{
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
}

} // namespace detail
} // namespace dh::source_control
