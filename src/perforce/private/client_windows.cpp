#include "provider_detail.hpp"

namespace dh::source_control
{
namespace fs = std::filesystem;

namespace detail
{
dh::Error evidence_error(std::string reason)
{
    return {ErrorCode::DependencyFailure, std::move(reason)};
}

dh::Error workspace_error()
{
    return {ErrorCode::IoFailure, "Cannot verify Perforce workspace paths"};
}

Result<fs::path> selected_path(std::string_view value)
{
    auto path = platform::path_from_utf8(value);
    if (!path)
    {
        return Result<fs::path>::failure(workspace_error());
    }

    return path;
}

Result<bool> equivalent_path(const fs::path &expected, std::string_view observed)
{
    auto path = selected_path(observed);
    if (!path)
    {
        return Result<bool>::failure(workspace_error());
    }

    std::error_code status;
    const bool equal = fs::equivalent(expected, *path.value_if(), status);
    if (status)
    {
        return Result<bool>::failure(workspace_error());
    }

    return Result<bool>::success(equal);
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

Result<std::string> generic(const fs::path &path)
{
    auto value = platform::path_to_utf8(path);
    if (auto *text = value.value_if())
    {
        std::ranges::replace(*text, '\\', '/');
    }

    return value;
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

std::string_view field(const Row &row, std::string_view key)
{
    const auto entry = row.find(key);
    return entry != row.end() ? std::string_view(entry->second) : std::string_view{};
}

Result<fs::path> external_file(const fs::path &root, std::string_view configured)
{
    auto path_result = selected_path(configured);
    if (auto *error = path_result.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    const auto &path = *path_result.value_if();

    std::error_code status;
    if (!path.is_absolute() || !fs::is_regular_file(path, status))
    {
        if (status && status != std::errc::no_such_file_or_directory)
        {
            return Result<fs::path>::failure(workspace_error());
        }

        return Result<fs::path>::failure(
            evidence_error("Perforce requires absolute operator files outside the workspace"));
    }

    auto canonical = fs::canonical(path, status);
    if (status)
    {
        return Result<fs::path>::failure(workspace_error());
    }

    auto contains = artifacts::contains_physical_path(root, canonical);
    if (!contains)
    {
        return Result<fs::path>::failure(workspace_error());
    }

    if (*contains.value_if())
    {
        return Result<fs::path>::failure(
            evidence_error("Perforce requires absolute operator files outside the workspace"));
    }

    return Result<fs::path>::success(std::move(canonical));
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

Result<std::set<std::string, std::less<>>> reviewed_publisher_paths(std::string_view destination)
{
    std::set<std::string, std::less<>> result{std::string(destination)};
    auto additional_result = setting("DARKHEPHY_P4_PUBLISH_ADDITIONAL_PATHS");
    if (auto *error = additional_result.error_if())
    {
        return Result<std::set<std::string, std::less<>>>::failure(std::move(*error));
    }

    const auto &additional = *additional_result.value_if();
    std::string_view configured(additional);
    if (configured.empty())
    {
        return Result<std::set<std::string, std::less<>>>::success(std::move(result));
    }

    for (;;)
    {
        const auto separator = configured.find(';');
        const auto path = configured.substr(0, separator);
        if (!artifacts::valid_depot_path(path) || !path.ends_with(".zip") ||
            opposite_update_path(destination, path) || !result.emplace(path).second)
        {
            return Result<std::set<std::string, std::less<>>>::failure(evidence_error(
                "Additional publisher grants must be distinct exact ZIP paths outside the opposite update "
                "channel"));
        }

        if (separator == configured.npos)
        {
            return Result<std::set<std::string, std::less<>>>::success(std::move(result));
        }

        configured.remove_prefix(separator + 1);
    }
}

Result<Scope> scope(const Client &client, const fs::path &directory)
{
    auto relative_result = client.relative(directory);
    if (auto *error = relative_result.error_if())
    {
        return Result<Scope>::failure(std::move(*error));
    }

    auto &relative = *relative_result.value_if();
    if (!relative.empty())
    {
        relative += '/';
    }

    return Result<Scope>::success(Scope{"//" + client.name + '/' + relative, client.stream + '/' + relative});
}

Result<void> require_read_scope(const Client &client, const Scope &scope)
{
    auto protections_result = client.read({"protects", scope.depot + "..."}, {"depotFile", "perm", "unmap"});
    if (auto *error = protections_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &protections = *protections_result.value_if();
    bool covered = false;
    for (const auto &row : protections)
    {
        const auto path = field(row, "depotFile");
        const auto permission = field(row, "perm");
        if (path.starts_with('-') || row.contains("unmap") || permission.starts_with('='))
        {
            return Result<void>::failure(evidence_error("Perforce scope has exclusionary protections"));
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
        return Result<void>::failure(
            evidence_error("Perforce requires provable read access to the complete source scope"));
    }

    return Result<void>::success();
}

Result<std::string> Client::relative(const fs::path &path) const
{
    std::error_code status;
    const auto relative = fs::relative(path, root, status);
    if (status)
    {
        return Result<std::string>::failure(workspace_error());
    }

    auto text_result = generic(relative);
    if (auto *error = text_result.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    const auto &text = *text_result.value_if();

    if (text == ".")
    {
        return Result<std::string>::success();
    }

    if (!unambiguous_relative_path(text))
    {
        return Result<std::string>::failure(evidence_error(
            "Perforce project or engine path is outside the client or uses an unsupported mapping"));
    }

    return text_result;
}

Result<void> Client::check_mapping(const fs::path &anchor) const
{
    auto path_result = relative(anchor);
    if (auto *error = path_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &path = *path_result.value_if();

    const auto client_path = "//" + name + "/" + path;
    auto row_result = one({"where", client_path}, {"clientFile", "depotFile", "path", "unmap"});
    if (auto *error = row_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &row = *row_result.value_if();

    if (row.contains("unmap") || field(row, "clientFile") != client_path ||
        field(row, "depotFile") != stream + "/" + path)
    {
        return Result<void>::failure(evidence_error("Perforce anchor does not map to the selected stream"));
    }

    auto same_result = equivalent_path(anchor, field(row, "path"));
    if (auto *error = same_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &same = *same_result.value_if();

    if (!same)
    {
        return Result<void>::failure(evidence_error("Perforce anchor does not map to the selected stream"));
    }

    return Result<void>::success();
}

bool Client::matches_client(const Row &info, const Row &spec) const
{
    return field(info, "clientName") == name && field(spec, "Client") == name &&
           field(info, "caseHandling") == "insensitive";
}

Result<void> Client::validate_source(const Row &info, const Row &spec)
{
    stream = field(spec, "Stream");
    const auto view = stream + "/... //" + name + "/...";
    if (!matches_client(info, spec) || !stream.starts_with("//") ||
        !valid_scope(std::string_view(stream).substr(2)) || field(spec, "View0") != view ||
        std::ranges::any_of(
            spec, [](const auto &item) { return item.first.starts_with("View") && item.first != "View0"; }) ||
        spec.contains("AltRoots0") || spec.contains("StreamAtChange") ||
        (!field(spec, "Host").empty() &&
         _stricmp(spec.at("Host").c_str(), std::string(field(info, "clientHost")).c_str()) != 0))
    {
        return Result<void>::failure(evidence_error(
            "Perforce client root, host, stream or view does not match the supported binding"));
    }

    auto server_root_result = equivalent_path(root, field(info, "clientRoot"));
    if (auto *error = server_root_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &server_root = *server_root_result.value_if();
    auto client_root_result = equivalent_path(root, field(spec, "Root"));
    if (auto *error = client_root_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &client_root = *client_root_result.value_if();

    if (!server_root || !client_root)
    {
        return Result<void>::failure(evidence_error(
            "Perforce client root, host, stream or view does not match the supported binding"));
    }

    return Result<void>::success();
}

Result<void> Client::validate_publisher_identity(const Row &info, const Row &spec) const
{
    if (!matches_client(info, spec) || field(spec, "Owner") != user || field(spec, "Host").empty() ||
        _stricmp(spec.at("Host").c_str(), std::string(field(info, "clientHost")).c_str()) != 0 ||
        !field(spec, "Options").starts_with("noallwrite") ||
        field(spec, "Options").find(" locked ") == std::string::npos || spec.contains("AltRoots0") ||
        spec.contains("StreamAtChange"))
    {
        return Result<void>::failure(evidence_error(
            "Publisher client must be locked, host-bound and mapped to the single granted archive"));
    }

    return Result<void>::success();
}

static Result<void> validate_roots(const fs::path &root, const Row &info, const Row &spec)
{
    auto server_root_result = equivalent_path(root, field(info, "clientRoot"));
    if (auto *error = server_root_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &server_root = *server_root_result.value_if();
    auto client_root_result = equivalent_path(root, field(spec, "Root"));
    if (auto *error = client_root_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &client_root = *client_root_result.value_if();

    if (!server_root || !client_root)
    {
        return Result<void>::failure(evidence_error(
            "Publisher client must be locked, host-bound and mapped to the single granted archive"));
    }

    return Result<void>::success();
}

static bool publisher_in_stream(std::string_view stream, std::string_view destination)
{
    return stream.starts_with("//") && valid_scope(stream.substr(2)) &&
           destination.starts_with(std::string(stream) + "/");
}

Result<void> Client::validate_publisher(const Row &info, const Row &spec, std::string_view destination)
{
    stream = field(spec, "Stream");
    const auto prefix = stream + "/";
    if (!stream.empty() && !publisher_in_stream(stream, destination))
    {
        return Result<void>::failure(evidence_error("Publisher stream does not contain the granted archive"));
    }

    const auto relative =
        stream.empty() ? destination.substr(destination.rfind('/') + 1) : destination.substr(prefix.size());
    const auto mapping = "//" + name + "/" + std::string(relative);
    const auto view = field(spec, "View0");
    const bool exact = view == std::string(destination) + " " + mapping;
    const bool complete_stream = !stream.empty() && view == prefix + "... //" + name + "/...";
    const auto limit = field(spec, "LimitView0");
    const bool limited = limit == destination || limit == mapping;

    auto identity_result = validate_publisher_identity(info, spec);
    if (auto *error = identity_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto valid_view = [&](const auto &item) {
        return (item.first.starts_with("View") && item.first != "View0") ||
               (item.first.starts_with("LimitView") && item.first != "LimitView0");
    };
    if ((!exact && !complete_stream) || (!limit.empty() && !limited) || std::ranges::any_of(spec, valid_view))
    {
        return Result<void>::failure(evidence_error(
            "Publisher client must be locked, host-bound and mapped to the single granted archive"));
    }

    auto roots_result = validate_roots(root, info, spec);
    if (auto *error = roots_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto permissions_result = validate_publisher_permissions(destination, limited);
    if (auto *error = permissions_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return validate_publisher_mapping(destination, mapping, relative);
}

static bool unexpected_write(std::string_view permission, std::string_view granted,
                             std::string_view destination, const std::set<std::string, std::less<>> &approved,
                             bool limited)
{
    const bool outside_exact_client = limited && artifacts::valid_depot_path(granted) &&
                                      granted.ends_with(".zip") &&
                                      !opposite_update_path(destination, granted);
    const bool writable =
        permission == "open" || permission == "write" || permission == "=open" || permission == "=write";
    return permission == "admin" || permission == "super" ||
           (writable && !approved.contains(granted) && !outside_exact_client);
}

Result<void> Client::validate_publisher_permissions(std::string_view destination, bool limited) const
{
    auto approved_paths_result = reviewed_publisher_paths(destination);
    if (auto *error = approved_paths_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &approved_paths = *approved_paths_result.value_if();
    auto protections_result = read({"protects", "//..."}, {"depotFile", "perm", "unmap"});
    if (auto *error = protections_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &protections = *protections_result.value_if();
    for (const auto &rule : protections)
    {
        const auto permission = field(rule, "perm");
        const auto granted = field(rule, "depotFile");
        if (rule.contains("unmap") || granted.starts_with('-'))
        {
            continue;
        }

        if (unexpected_write(permission, granted, destination, approved_paths, limited))
        {
            return Result<void>::failure(evidence_error(
                "Publisher identity has mutable Perforce access outside the reviewed exact archives"));
        }
    }

    return Result<void>::success();
}

Result<void> Client::validate_publisher_mapping(std::string_view destination, const std::string &mapping,
                                                std::string_view relative)
{
    auto relative_path_result = selected_path(relative);
    if (auto *error = relative_path_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &relative_path = *relative_path_result.value_if();

    publication_file = root / relative_path;
    auto mapped_result =
        one({"where", std::string(destination)}, {"clientFile", "depotFile", "path", "unmap"});
    if (auto *error = mapped_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &mapped = *mapped_result.value_if();
    auto reported_result = selected_path(field(mapped, "path"));
    if (auto *error = reported_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &reported = *reported_result.value_if();

    std::error_code status;
    const auto canonical = fs::weakly_canonical(publication_file, status);
    if (status)
    {
        return Result<void>::failure(workspace_error());
    }

    if (mapped.contains("unmap") || field(mapped, "depotFile") != destination ||
        field(mapped, "clientFile") != mapping ||
        reported.lexically_normal() != publication_file.lexically_normal() || canonical != publication_file)
    {
        return Result<void>::failure(
            evidence_error("Publisher archive mapping does not match the granted path"));
    }

    return Result<void>::success();
}

} // namespace detail
} // namespace dh::source_control
