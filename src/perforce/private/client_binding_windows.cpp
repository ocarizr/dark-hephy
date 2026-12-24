#include "provider_detail.hpp"

namespace dh::source_control
{
namespace fs = std::filesystem;

namespace detail
{
static Result<void> validate_endpoint(const std::string &port)
{
    auto address = std::string_view(port);
    for (auto prefix : {std::string_view("ssl:"), std::string_view("tcp:"), std::string_view("ssl4:"),
                        std::string_view("tcp4:")})
    {
        if (address.starts_with(prefix))
        {
            address.remove_prefix(prefix.size());
            break;
        }
    }

    const auto separator = address.rfind(':');
    const auto host = address.substr(0, separator);
    const auto invalid_endpoint = [] {
        return Result<void>::failure(evidence_error(
            "Perforce requires an operator-selected TCP endpoint, executable, user and client"));
    };
    if (separator == address.npos || separator == 0 ||
        address.find_first_not_of(endpoint_characters) != address.npos)
    {
        return invalid_endpoint();
    }

    auto port_number = number(std::string_view(address).substr(separator + 1));
    if (auto *error = port_number.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const bool local = host == "127.0.0.1" || host == "[::1]" || host == "localhost";
    if (*port_number.value_if() > 65535 || (address.front() != '[' && address.find(':') != separator) ||
        (!ssl_endpoint(port) && !local))
    {
        return invalid_endpoint();
    }

    return Result<void>::success();
}

Result<void> Client::validate_connection() const
{
    if (exe.extension() != ".exe" || !valid_component(name) || !valid_component(user))
    {
        return Result<void>::failure(evidence_error(
            "Perforce requires an operator-selected TCP endpoint, executable, user and client"));
    }

    return validate_endpoint(port);
}

static Result<bool> overlaps_source(const Client &client, const fs::path &tickets)
{
    auto source_client_result = setting("P4CLIENT");
    if (auto *error = source_client_result.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto &source_client = *source_client_result.value_if();
    auto source_user_result = setting("P4USER");
    if (auto *error = source_user_result.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto &source_user = *source_user_result.value_if();

    if (_stricmp(client.name.c_str(), source_client.c_str()) == 0 ||
        _stricmp(client.user.c_str(), source_user.c_str()) == 0)
    {
        return Result<bool>::success(true);
    }

    for (const auto *candidate : {&client.root, &client.exe, &tickets})
    {
        auto overlap_result = in_workspace(*candidate);
        if (auto *error = overlap_result.error_if())
        {
            return Result<bool>::failure(std::move(*error));
        }

        const auto &overlap = *overlap_result.value_if();

        if (overlap)
        {
            return Result<bool>::success(true);
        }
    }

    auto configured_result = setting(workspace_setting);
    if (auto *error = configured_result.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto &configured = *configured_result.value_if();
    auto source_path_result = selected_path(configured);
    if (auto *error = source_path_result.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto &source_path = *source_path_result.value_if();

    std::error_code status;
    const auto source_root = fs::canonical(source_path, status);
    if (status)
    {
        return Result<bool>::failure(workspace_error());
    }

    auto contains = artifacts::contains_physical_path(client.root, source_root);
    if (!contains)
    {
        return Result<bool>::failure(workspace_error());
    }

    if (*contains.value_if())
    {
        return Result<bool>::success(true);
    }

    auto source_ticket_result = setting("P4TICKETS");
    if (auto *error = source_ticket_result.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto &source_ticket = *source_ticket_result.value_if();

    return equivalent_path(tickets, source_ticket);
}

static Result<void> require_unused(const fs::path &path, std::string_view reason)
{
    std::error_code status;
    const auto entry = fs::symlink_status(path, status);
    if (status && status != std::errc::no_such_file_or_directory)
    {
        return Result<void>::failure(workspace_error());
    }

    if (fs::exists(entry))
    {
        return Result<void>::failure(evidence_error(std::string(reason)));
    }

    return Result<void>::success();
}

Result<void> Client::configure_process(std::string_view destination)
{
    auto ticket_setting_result = setting(destination.empty() ? "P4TICKETS" : "DARKHEPHY_P4_PUBLISH_TICKETS");
    if (auto *error = ticket_setting_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &ticket_setting = *ticket_setting_result.value_if();
    auto tickets_result = external_file(root, ticket_setting);
    if (auto *error = tickets_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &tickets = *tickets_result.value_if();

    if (!destination.empty())
    {
        auto overlap_result = overlaps_source(*this, tickets);
        if (auto *error = overlap_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto &overlap = *overlap_result.value_if();

        if (overlap)
        {
            return Result<void>::failure(evidence_error("Perforce publication requires a separate identity, "
                                                        "ticket and client outside the source workspace"));
        }
    }

    const auto unused_aliases = tickets.parent_path() / ".darkhephy-unused-p4-aliases";
    auto aliases_result =
        require_unused(unused_aliases, "Reserved operator Perforce aliases path is occupied");
    if (auto *error = aliases_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    for (auto directory = exe.parent_path(); !directory.empty(); directory = directory.parent_path())
    {
        auto config_result =
            require_unused(directory / unused_config, "Reserved Perforce configuration filename is occupied");
        if (auto *error = config_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (directory == directory.root_path())
        {
            break;
        }
    }

    process.environment.emplace("P4TICKETS", tickets);
    if (ssl_endpoint(port))
    {
        auto trust_setting_result = setting("P4TRUST");
        if (auto *error = trust_setting_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto &trust_setting = *trust_setting_result.value_if();
        auto trust_result = external_file(root, trust_setting);
        if (auto *error = trust_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto &trust = *trust_result.value_if();

        process.environment.emplace("P4TRUST", trust);
    }

    process.environment.emplace("P4PASSWD", "");
    process.environment.emplace("P4HOST", "");
    process.environment.emplace("P4ALIASES", unused_aliases);
    // P4 can persist connection preferences even during a read. A child of the
    // existing regular ticket file cannot be opened as an environment file.
    process.environment.emplace("P4ENVIRO", tickets / "unavailable");
    process.environment.emplace("P4CONFIG", unused_config);
    return Result<void>::success();
}

static Result<void> load_identity(Client &client, bool publisher)
{
    struct Binding
    {
        std::string Client::*member;
        const char *source;
        const char *publisher;
    };

    constexpr Binding settings[]{
        {&Client::port, "P4PORT", "DARKHEPHY_P4_PUBLISH_PORT"},
        {&Client::name, "P4CLIENT", "DARKHEPHY_P4_PUBLISH_CLIENT"},
        {&Client::user, "P4USER", "DARKHEPHY_P4_PUBLISH_USER"},
    };
    for (const auto &binding : settings)
    {
        auto value_result = setting(publisher ? binding.publisher : binding.source);
        if (auto *error = value_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        client.*binding.member = std::move(*value_result.value_if());
    }

    return Result<void>::success();
}

Result<void> bind_client(Client &client, std::string_view destination)
{
    auto configured_root_result =
        setting(destination.empty() ? workspace_setting : "DARKHEPHY_P4_PUBLISH_ROOT");
    if (auto *error = configured_root_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &configured_root = *configured_root_result.value_if();
    auto root_path_result = selected_path(configured_root);
    if (auto *error = root_path_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &root_path = *root_path_result.value_if();

    std::error_code status;
    client.root = fs::canonical(root_path, status);
    if (status)
    {
        return Result<void>::failure(workspace_error());
    }

    auto configured_exe_result = setting("DARKHEPHY_P4_EXE");
    if (auto *error = configured_exe_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &configured_exe = *configured_exe_result.value_if();
    auto exe_result = external_file(client.root, configured_exe);
    if (auto *error = exe_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    client.exe = std::move(*exe_result.value_if());
    auto identity_result = load_identity(client, !destination.empty());
    if (auto *error = identity_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto connection_result = client.validate_connection();
    if (auto *error = connection_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto process_result = client.configure_process(destination);
    if (auto *error = process_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto info_result = client.one({"info"}, {"clientName", "clientRoot", "clientHost", "caseHandling"});
    if (auto *error = info_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &info = *info_result.value_if();
    auto spec_result = client.one({"client", "-o", client.name},
                                  {"Client", "Root", "Host", "Stream", "AltRoots0", "StreamAtChange", "View0",
                                   "Owner", "Options", "LimitView0"});
    if (auto *error = spec_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &spec = *spec_result.value_if();

    auto binding_result = destination.empty() ? client.validate_source(info, spec)
                                              : client.validate_publisher(info, spec, destination);
    if (auto *error = binding_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::success();
}

Result<Client> connect(std::string_view destination)
{
    Client client;
    auto bound = bind_client(client, destination);
    if (auto *error = bound.error_if())
    {
        return Result<Client>::failure(std::move(*error));
    }

    return Result<Client>::success(std::move(client));
}

} // namespace detail
} // namespace dh::source_control
