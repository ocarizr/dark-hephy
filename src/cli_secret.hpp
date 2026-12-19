#pragma once
#include <darkhephy/platform_contracts/process.hpp>

#include "cli_publication.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <exception>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace dh::cli
{
inline std::optional<fs::path> operator_file(std::string_view name, const fs::path &checkout)
{
    const auto requested = from_utf8(name);
    std::error_code error;
    if (!requested.is_absolute())
    {
        return {};
    }

    const auto resolved = fs::canonical(requested, error);
    if (error || !fs::is_regular_file(resolved, error) ||
        artifacts::contains_physical_path(checkout, resolved))
    {
        return {};
    }

    return resolved;
}

inline constexpr auto secret_denied = "Operator profile denies the selected secret consumer";
inline constexpr auto secret_unavailable = "Secret retrieval failed or the secret provider is unavailable";

struct SecretInvocation
{
    fs::path python;
    fs::path worker;
    SecretGrant grant;
};

inline SecretInvocation secret_invocation(const OperatorProfile &profile, const fs::path &definition,
                                          std::string_view workflow, size_t index,
                                          const SecretBinding &binding)
{
    constexpr auto denied = secret_denied;
    const auto actual = fs::canonical(definition);
    const auto checkout = actual.parent_path();
    const auto *profile_path = std::getenv(profile_environment);
    if (!profile_path || !operator_file(profile_path, checkout))
    {
        throw std::invalid_argument(denied);
    }

    const auto config = profile.current();
    if (!config || !config->secrets || !config->effects.contains("read_secret"))
    {
        throw std::invalid_argument(denied);
    }

    const auto &access = *config->secrets;
    const auto store = access.stores.find(binding.store);
    if (store == access.stores.end() || store->second.provider != binding.provider)
    {
        throw std::invalid_argument(denied);
    }

    const auto entry = store->second.grants.find(binding.name);
    if (entry == store->second.grants.end())
    {
        throw std::invalid_argument(denied);
    }

    const auto &grant = entry->second;
    const auto expected = from_utf8(grant.definition);
    std::error_code error;
    if (grant.workflow != workflow || grant.step != std::to_string(index) || !expected.is_absolute() ||
        fs::canonical(expected, error) != actual || error)
    {
        throw std::invalid_argument(denied);
    }

    const auto python = operator_file(access.python, checkout);
    const auto worker = operator_file(access.worker, checkout);
    if (!python || !worker)
    {
        throw std::invalid_argument(denied);
    }

#ifdef _WIN32
    if (python->extension() != L".exe")
    {
        throw std::invalid_argument(denied);
    }
#endif

    return {*python, *worker, grant};
}

inline int consume_secret(const OperatorProfile &profile, const fs::path &definition,
                          std::string_view workflow, size_t index, const SecretBinding &binding,
                          const platform::ProcessContext &context)
{
    const auto invocation = secret_invocation(profile, definition, workflow, index, binding);
    const auto &grant = invocation.grant;
    const auto consumer = operator_file(grant.consumer, fs::canonical(definition).parent_path());
    if (!consumer)
    {
        throw std::invalid_argument(secret_denied);
    }

#ifdef _WIN32
    if (consumer->extension() != L".exe")
    {
        throw std::invalid_argument(secret_denied);
    }
#endif

    constexpr int worker_consumer_failure = 3;
    int status;
    try
    {
        fs::path working_directory;
#ifdef _WIN32
        working_directory = invocation.worker.parent_path();
#endif
        const std::vector<std::string> arguments{"-I",
                                                 "-B",
                                                 path_utf8(invocation.worker),
                                                 std::string(secret_provider_name(binding.provider)),
                                                 grant.scope,
                                                 grant.identifier,
                                                 grant.version,
                                                 grant.identity,
                                                 path_utf8(*consumer)};
        status = platform::run_process({invocation.python,
                                        arguments,
                                        {{}, context.cancelled},
                                        {},
                                        working_directory,
                                        {},
                                        {},
                                        platform::ProcessOutput::Discard});
    }
    catch (const std::exception &)
    {
        throw std::runtime_error(secret_unavailable);
    }

    if (status == worker_consumer_failure)
    {
        throw std::runtime_error("The approved secret consumer failed");
    }

    if (status != 0)
    {
        throw std::runtime_error(secret_unavailable);
    }

    return status;
}

#ifdef _WIN32
class PrivateCredentialResponse
{
  public:
    PrivateCredentialResponse() = default;

    ~PrivateCredentialResponse()
    {
        SecureZeroMemory(value.data(), sizeof(value));
    }

    PrivateCredentialResponse(const PrivateCredentialResponse &) = delete;
    PrivateCredentialResponse &operator=(const PrivateCredentialResponse &) = delete;

    std::array<wchar_t, 1024> value{};
};

class SmbLogon
{
  public:
    explicit SmbLogon(std::span<const wchar_t> credential)
    {
        const auto field = [&] {
            const auto end = std::ranges::find(credential, L'\0');
            if (end == credential.end())
            {
                throw std::runtime_error("Invalid SMB credential response");
            }

            const auto *text = credential.data();
            credential = credential.subspan(static_cast<size_t>(end - credential.begin()) + 1);
            return text;
        };

        const auto *username = field();
        const auto *domain = field();
        const auto *password = field();
        if (!*username || !*password ||
            !LogonUserW(username, *domain ? domain : nullptr, password, LOGON32_LOGON_NEW_CREDENTIALS,
                        LOGON32_PROVIDER_WINNT50, &token))
        {
            throw std::runtime_error("Could not establish the isolated SMB network logon");
        }

        if (!ImpersonateLoggedOnUser(token))
        {
            CloseHandle(token);
            throw std::runtime_error("Could not activate the isolated SMB network logon");
        }
    }

    ~SmbLogon()
    {
        if (!RevertToSelf())
        {
            std::terminate();
        }

        CloseHandle(token);
    }

    SmbLogon(const SmbLogon &) = delete;
    SmbLogon &operator=(const SmbLogon &) = delete;

  private:
    HANDLE token = nullptr;
};

inline void private_credential(const SecretInvocation &invocation, SecretProvider provider,
                               std::string_view mode, PrivateCredentialResponse &response,
                               const platform::ProcessContext &context)
{
    const auto &grant = invocation.grant;
    try
    {
        constexpr unsigned secret_timeout_ms = 60000;
        const std::vector<std::string> arguments{"-I",
                                                 "-B",
                                                 path_utf8(invocation.worker),
                                                 std::string(mode),
                                                 std::string(secret_provider_name(provider)),
                                                 grant.scope,
                                                 grant.identifier,
                                                 grant.version,
                                                 grant.identity};
        const int status = platform::run_process({invocation.python,
                                                  arguments,
                                                  {{}, context.cancelled},
                                                  {},
                                                  invocation.worker.parent_path(),
                                                  std::chrono::milliseconds(secret_timeout_ms),
                                                  {},
                                                  platform::ProcessOutput::Discard,
                                                  std::as_writable_bytes(std::span(response.value))});
        if (status != 0)
        {
            throw std::runtime_error(secret_unavailable);
        }
    }
    catch (const std::exception &)
    {
        throw std::runtime_error(secret_unavailable);
    }

    if (context.cancelled && context.cancelled())
    {
        throw std::runtime_error("Run cancelled");
    }
}

inline SmbLogon logon_smb(const OperatorProfile &profile, const fs::path &definition,
                          std::string_view workflow, size_t index, const SecretBinding &binding,
                          const platform::ProcessContext &context)
{
    const auto invocation = secret_invocation(profile, definition, workflow, index, binding);
    const auto &grant = invocation.grant;
    if (grant.consumer != smb_secret_consumer)
    {
        throw std::invalid_argument(secret_denied);
    }

    PrivateCredentialResponse response;
    private_credential(invocation, binding.provider, "--smb", response, context);

    return SmbLogon(response.value);
}

inline bool fixed_local_path(const fs::path &path)
{
    return GetDriveTypeW(path.root_path().c_str()) == DRIVE_FIXED;
}
#endif
} // namespace dh::cli
