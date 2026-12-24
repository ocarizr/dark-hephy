#pragma once
#include <platform_contracts/network_logon.hpp>
#include <platform_contracts/process.hpp>
#include <result/throwing_boundary.hpp>

#include <algorithm>
#include <application/publication_policy.hpp>
#include <array>
#include <exception>
#include <vector>

namespace dh::production
{
inline int secret_worker_status(const platform::ProcessRequest &request)
{
    auto result = platform::run_process(request);
    if (const auto *error = result.error_if();
        error && (error->code == ErrorCode::Unavailable || error->code == ErrorCode::IoFailure))
    {
        return 1;
    }

    return dh::legacy::value_or_throw(std::move(result));
}

inline std::optional<fs::path> operator_file(std::string_view name, const fs::path &checkout)
{
    const auto requested = from_utf8(name);
    std::error_code error;
    if (!requested.is_absolute())
    {
        return {};
    }

    const auto resolved = fs::canonical(requested, error);
    if (error || !fs::is_regular_file(resolved, error))
    {
        return {};
    }

    auto inside = artifacts::contains_physical_path(checkout, resolved);
    if (!inside || *inside.value_if())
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

inline const auto &verify_secret_grant(const auto &access, const fs::path &actual, std::string_view workflow,
                                       size_t index, const SecretBinding &binding)
{
    constexpr auto denied = secret_denied;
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

    return grant;
}

inline SecretInvocation secret_invocation(const OperatorProfile &profile, const fs::path &definition,
                                          std::string_view workflow, size_t index,
                                          const SecretBinding &binding)
{
    constexpr auto denied = secret_denied;
    const auto actual = fs::canonical(definition);
    const auto checkout = actual.parent_path();
    const auto profile_path = platform::environment_bytes(profile_environment);
    if (!profile_path || !operator_file(*profile_path, checkout))
    {
        throw std::invalid_argument(denied);
    }

    const auto config = profile.current();
    if (!config || !config->secrets || !config->effects.contains("read_secret"))
    {
        throw std::invalid_argument(denied);
    }

    const auto &access = *config->secrets;
    const auto &grant = verify_secret_grant(access, actual, workflow, index, binding);
    const auto python = operator_file(access.python, checkout);
    const auto worker = operator_file(access.worker, checkout);
    if (!python || !worker)
    {
        throw std::invalid_argument(denied);
    }

    if (current_host_target() == HostTarget::Windows && python->extension() != ".exe")
    {
        throw std::invalid_argument(denied);
    }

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

    if (current_host_target() == HostTarget::Windows && consumer->extension() != ".exe")
    {
        throw std::invalid_argument(secret_denied);
    }

    constexpr int worker_consumer_failure = 3;
    int status;
    try
    {
        const auto working_directory =
            current_host_target() == HostTarget::Windows ? invocation.worker.parent_path() : fs::path{};
        const std::vector<std::string> arguments{"-I",
                                                 "-B",
                                                 path_utf8(invocation.worker),
                                                 std::string(secret_provider_name(binding.provider)),
                                                 grant.scope,
                                                 grant.identifier,
                                                 grant.version,
                                                 grant.identity,
                                                 path_utf8(*consumer)};
        status = secret_worker_status({invocation.python,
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

class PrivateCredentialResponse
{
  public:
    PrivateCredentialResponse() = default;

    ~PrivateCredentialResponse()
    {
        platform::clear_credential(value);
    }

    PrivateCredentialResponse(const PrivateCredentialResponse &) = delete;
    PrivateCredentialResponse &operator=(const PrivateCredentialResponse &) = delete;

    std::array<wchar_t, 1024> value{};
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
        const int status = secret_worker_status({invocation.python,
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

inline std::unique_ptr<platform::NetworkLogon> logon_smb(const OperatorProfile &profile,
                                                         const fs::path &definition,
                                                         std::string_view workflow, size_t index,
                                                         const SecretBinding &binding,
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

    return dh::legacy::value_or_throw(platform::start_network_logon(response.value));
}

} // namespace dh::production
