#pragma once

#include "darkhephy/perforce/perforce_source.hpp"
#include "perforce_binding.hpp"
#include <algorithm>
#include <charconv>
#include <cstring>
#include <darkhephy/artifacts/artifact_options.hpp>
#include <darkhephy/artifacts/contracts/file_readback.hpp>
#include <darkhephy/artifacts/verified_archive.hpp>
#include <darkhephy/models/json.hpp>
#include <darkhephy/models/json_fields.hpp>
#include <darkhephy/platform_contracts/files.hpp>
#include <darkhephy/platform_contracts/paths.hpp>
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

namespace detail
{
inline constexpr auto path_characters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_.";
inline constexpr auto endpoint_characters =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.-:_[]";
inline constexpr auto reserved_path_characters = "\\:*?\"<>|%@#";
inline constexpr auto lower_hex = "0123456789abcdef";
inline constexpr auto small_command_timeout_ms = 15000u;
inline constexpr auto inventory_timeout_ms = 600000u;
inline constexpr size_t small_output_limit = 1024 * 1024;
inline constexpr size_t inventory_limit = 128 * small_output_limit;
inline constexpr auto perforce_empty = "17";
inline constexpr auto unused_config = ".darkhephy-unused-p4-config";
using Row = std::map<std::string, std::string, std::less<>>;
using Rows = std::vector<Row>;

class EvidenceError : public std::runtime_error
{
  public:
    using std::runtime_error::runtime_error;
};

struct Scope
{
    std::string client;
    std::string depot;
};

class Client;
[[noreturn]] void fail(const char *reason);
bool digest(std::string_view text);
bool valid_component(std::string_view value);
bool valid_scope(std::string_view relative);
std::string generic(const fs::path &path);
bool unambiguous_relative_path(std::string_view path);
bool ssl_endpoint(std::string_view endpoint);
std::int64_t number(std::string_view value);
std::string_view field(const Row &row, std::string_view key);
std::string decode(std::string_view raw, bool description);
bool requested_field(std::span<const std::string_view> keys, std::string_view key);
Rows parse_response(std::string_view text, std::span<const std::string_view> keys, bool allow_no_matches);
fs::path external_file(const fs::path &root, std::string_view configured);
bool opposite_update_path(std::string_view destination, std::string_view candidate);
std::set<std::string, std::less<>> reviewed_publisher_paths(std::string_view destination);
Scope scope(const Client &client, const fs::path &directory);
void require_read_scope(const Client &client, const Scope &scope);
Revisions synced(const Client &client, const Scope &scope, bool allow_empty = false);
Revisions submitted(const Client &client, const Scope &scope, std::int64_t change, bool allow_empty = false);
bool dirty(const Client &client, const Scope &scope, const std::vector<std::string> &compare);
bool dirty(const Client &client, const Scope &scope);
std::vector<std::string> non_engine_comparisons(const Scope &stream, const Scope &engine,
                                                const Revisions &have);
std::optional<std::int64_t> code_change(const Client &client, const Scope &scope, std::int64_t change);
std::int64_t latest_have(const Revisions &have);
bool ugs_configuration(const Revisions &have);
bool has_unsupported_ugs_settings(const fs::path &path);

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
        validate_connection();
        configure_process(destination);
        const auto info = one({"info"}, {"clientName", "clientRoot", "clientHost", "caseHandling"});
        const auto spec =
            one({"client", "-o", name}, {"Client", "Root", "Host", "Stream", "AltRoots0", "StreamAtChange",
                                         "View0", "Owner", "Options", "LimitView0"});
        if (destination.empty())
        {
            validate_source(info, spec);
        }
        else
        {
            validate_publisher(info, spec, destination);
        }
    }

  private:
    void validate_connection() const;
    void configure_process(std::string_view destination);
    bool matches_client(const Row &info, const Row &spec) const;
    void validate_source(const Row &info, const Row &spec);
    void validate_publisher(const Row &info, const Row &spec, std::string_view destination);
    void validate_publisher_permissions(std::string_view destination, bool limited) const;
    void validate_publisher_mapping(std::string_view destination, const std::string &mapping,
                                    std::string_view relative);
    void validate_publisher_identity(const Row &info, const Row &spec) const;

  public:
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

} // namespace detail
} // namespace dh::source_control
