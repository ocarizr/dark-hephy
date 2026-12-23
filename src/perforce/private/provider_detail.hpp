#pragma once

#include "command_binding.hpp"
#include "tagged_response.hpp"
#include <algorithm>
#include <artifacts/contracts/file_readback.hpp>
#include <artifacts/models/publication_options.hpp>
#include <artifacts/verified_archive.hpp>
#include <charconv>
#include <cstring>
#include <fstream>
#include <models/json.hpp>
#include <models/json_fields.hpp>
#include <perforce/source.hpp>
#include <platform_contracts/effects.hpp>
#include <platform_contracts/files.hpp>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/process.hpp>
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
inline constexpr auto unused_config = ".darkhephy-unused-p4-config";

struct Scope
{
    std::string client;
    std::string depot;
};

class Client;

struct ImportManifest
{
    std::string bytes;
    std::string sha256;
};

Result<ImportManifest> load_import(const Client &client);
Result<bool> within_root(const fs::path &root, const fs::path &path);
Result<void> check_import(const ImportManifest &manifest, const Client &client, const fs::path &root,
                          const Scope &engine, const Revisions &have, std::int64_t change,
                          GitRevisionView expected_engine, const fs::path &work = {},
                          const std::function<void()> &checkpoint = {});
Result<bool> recheck_snapshot(const Client &client, const Scope &scope, const Revisions &have,
                              const std::vector<std::string> &compare, bool allow_empty = false,
                              std::optional<std::int64_t> expected_change = {});
dh::Error evidence_error(std::string reason);
dh::Error workspace_error();
Result<fs::path> selected_path(std::string_view value);
Result<bool> equivalent_path(const fs::path &expected, std::string_view observed);

// CPP-11 Artifacts still reports file verification failures by exception.
template <typename Operation>
Result<std::invoke_result_t<Operation>> inspect_artifact(Operation &&operation, std::string_view diagnostic)
{
    using Value = std::invoke_result_t<Operation>;
    try
    {
        return Result<Value>::success(std::forward<Operation>(operation)());
    }
    catch (const std::runtime_error &)
    {
        if (platform::cancellation_requested())
        {
            return Result<Value>::failure({ErrorCode::Cancelled, "Run cancelled"});
        }

        return Result<Value>::failure({ErrorCode::DependencyFailure, std::string(diagnostic)});
    }
    catch (const std::invalid_argument &)
    {
        return Result<Value>::failure({ErrorCode::DependencyFailure, std::string(diagnostic)});
    }
}

bool digest(std::string_view text);
bool valid_component(std::string_view value);
bool valid_scope(std::string_view relative);
Result<std::string> generic(const fs::path &path);
bool unambiguous_relative_path(std::string_view path);
bool ssl_endpoint(std::string_view endpoint);
std::string_view field(const Row &row, std::string_view key);
Result<fs::path> external_file(const fs::path &root, std::string_view configured);
bool opposite_update_path(std::string_view destination, std::string_view candidate);
Result<std::set<std::string, std::less<>>> reviewed_publisher_paths(std::string_view destination);
Result<Scope> scope(const Client &client, const fs::path &directory);
Result<void> require_read_scope(const Client &client, const Scope &scope);
Result<Revisions> synced(const Client &client, const Scope &scope, bool allow_empty = false);
Result<Revisions> submitted(const Client &client, const Scope &scope, std::int64_t change,
                            bool allow_empty = false);
Result<bool> dirty(const Client &client, const Scope &scope, const std::vector<std::string> &compare);
Result<bool> dirty(const Client &client, const Scope &scope);
std::vector<std::string> non_engine_comparisons(const Scope &stream, const Scope &engine,
                                                const Revisions &have);
Result<std::optional<std::int64_t>> code_change(const Client &client, const Scope &scope,
                                                std::int64_t change);
std::int64_t latest_have(const Revisions &have);
bool ugs_configuration(const Revisions &have);
Result<bool> has_unsupported_ugs_settings(const fs::path &path);

class Client
{
  public:
    friend Result<void> bind_client(Client &client, std::string_view destination);

  private:
    Result<void> validate_connection() const;
    Result<void> configure_process(std::string_view destination);
    bool matches_client(const Row &info, const Row &spec) const;
    Result<void> validate_source(const Row &info, const Row &spec);
    Result<void> validate_publisher(const Row &info, const Row &spec, std::string_view destination);
    Result<void> validate_publisher_permissions(std::string_view destination, bool limited) const;
    Result<void> validate_publisher_mapping(std::string_view destination, const std::string &mapping,
                                            std::string_view relative);
    Result<void> validate_publisher_identity(const Row &info, const Row &spec) const;

  public:
    Result<std::string> relative(const fs::path &path) const;
    Result<void> check_mapping(const fs::path &anchor) const;

    Result<Rows> read(const std::vector<std::string> &command, std::initializer_list<std::string_view> keys,
                      bool allow_empty = false, size_t capacity = small_output_limit) const
    {
        std::vector<std::string> args{"-p", port, "-u", user, "-c", name, "-ztag", "-Mj"};
        args.insert(args.end(), command.begin(), command.end());
        std::vector<std::byte> contents(capacity);
        const auto timeout = capacity == inventory_limit ? inventory_timeout_ms : small_command_timeout_ms;
        auto invocation = request(args, timeout);
        invocation.private_response = contents;
        invocation.allow_empty_response = allow_empty;
        auto outcome = platform::run_process(invocation);
        if (const auto *error = outcome.error_if();
            error && error->code != ErrorCode::Unavailable && error->code != ErrorCode::IoFailure)
        {
            return Result<Rows>::failure(
                {error->code, "Cannot launch the operator-selected Perforce client"});
        }

        const auto end = std::ranges::find(contents, std::byte{});
        const std::string_view response(reinterpret_cast<const char *>(contents.data()),
                                        static_cast<size_t>(end - contents.begin()));
        if (!outcome || *outcome.value_if() != 0 || invalid_utf8(response))
        {
            return Result<Rows>::failure(evidence_error(
                "Perforce " + command.front() + " read failed, timed out or exceeded its response limit"));
        }

        auto result = parse_response(response, keys, allow_empty);
        if (auto *error = result.error_if())
        {
            // Malformed process output is dependency evidence, not a CLI input error.
            return Result<Rows>::failure(evidence_error(std::move(error->message)));
        }

        if (result.value_if()->empty() && !allow_empty)
        {
            return Result<Rows>::failure(
                evidence_error("Perforce returned no evidence for the selected scope"));
        }

        return result;
    }

    Result<void> write(const std::vector<std::string> &command, unsigned timeout = small_command_timeout_ms,
                       const fs::path &input = {}) const
    {
        std::vector<std::string> args{"-p", port, "-u", user, "-c", name};
        args.insert(args.end(), command.begin(), command.end());
        auto invocation = request(args, timeout);
        invocation.private_input = input;
        const auto outcome = platform::run_process(invocation);
        if (!outcome || *outcome.value_if() != 0)
        {
            return Result<void>::failure(
                {ErrorCode::DependencyFailure,
                 "Perforce " + command.front() + " failed or its result is unknown"});
        }

        return Result<void>::success();
    }

    Result<Row> one(const std::vector<std::string> &command,
                    std::initializer_list<std::string_view> keys) const
    {
        auto rows = read(command, keys);
        if (auto *error = rows.error_if())
        {
            return Result<Row>::failure(std::move(*error));
        }

        if (rows.value_if()->size() != 1)
        {
            return Result<Row>::failure(
                evidence_error("Perforce returned ambiguous client or mapping evidence"));
        }

        return Result<Row>::success(std::move(rows.value_if()->front()));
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

Result<Client> connect(std::string_view destination = {});

} // namespace detail
} // namespace dh::source_control
