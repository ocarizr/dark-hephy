#pragma once
#include <artifacts/publication_compatibility.hpp>
#include <language/definition_binding.hpp>
#include <platform_contracts/files.hpp>
#include <platform_contracts/network_logon.hpp>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/process.hpp>
#include <provisioning/preparation.hpp>
#include <result/result.hpp>
#include <workflow/planning.hpp>

#include <algorithm>
#include <array>
#include <vector>

namespace dh::production
{
namespace fs = std::filesystem;

inline constexpr auto profile_environment = "DARKHEPHY_PROFILE";
inline constexpr std::string_view smb_secret_consumer = "smb";
inline constexpr std::string_view http_secret_consumer = "http";

class OperatorProfile
{
  public:
    explicit OperatorProfile(const char *path) : profile_path(path)
    {
    }

    Result<const HostProfile *> get()
    {
        if (!profile && profile_path)
        {
            auto loaded = current();
            if (auto *error = loaded.error_if())
            {
                return Result<const HostProfile *>::failure(std::move(*error));
            }

            profile = std::move(*loaded.value_if());
        }

        return Result<const HostProfile *>::success(profile ? &*profile : nullptr);
    }

    Result<bool> outside(const fs::path &checkout) const
    {
        if (!profile_path)
        {
            return Result<bool>::success(false);
        }

        auto decoded = platform::path_from_utf8(profile_path);
        if (auto *error = decoded.error_if())
        {
            return Result<bool>::failure(std::move(*error));
        }

        std::error_code status;
        const auto path = fs::canonical(*decoded.value_if(), status);
        if (status)
        {
            return Result<bool>::failure(
                {ErrorCode::IoFailure,
                 fs::filesystem_error("canonical", *decoded.value_if(), status).what()});
        }

        auto inside = artifacts::contains_physical_path(checkout, path);
        if (auto *error = inside.error_if())
        {
            return Result<bool>::failure(std::move(*error));
        }

        return Result<bool>::success(!*inside.value_if());
    }

    Result<std::optional<HostProfile>> current() const
    {
        if (!profile_path)
        {
            return Result<std::optional<HostProfile>>::success();
        }

        auto decoded = platform::path_from_utf8(profile_path);
        if (auto *error = decoded.error_if())
        {
            return Result<std::optional<HostProfile>>::failure(std::move(*error));
        }

        const auto &path = *decoded.value_if();
        if (!path.is_absolute())
        {
            return Result<std::optional<HostProfile>>::failure(
                {ErrorCode::InvalidInput, "DARKHEPHY_PROFILE must be an absolute file path"});
        }

        auto source = platform::read_file(path, "Cannot open the operator profile");
        if (auto *error = source.error_if())
        {
            return Result<std::optional<HostProfile>>::failure(
                {ErrorCode::InvalidInput, std::move(error->message)});
        }

        auto parsed = parse_host_profile(*source.value_if());
        if (auto *error = parsed.error_if())
        {
            return Result<std::optional<HostProfile>>::failure(std::move(*error));
        }

        return Result<std::optional<HostProfile>>::success(std::move(*parsed.value_if()));
    }

    Result<provisioning::MachineInstallPolicy> current_machine_install() const
    {
        if (!profile_path)
        {
            return Result<provisioning::MachineInstallPolicy>::success();
        }

        auto decoded = platform::path_from_utf8(profile_path);
        if (auto *error = decoded.error_if())
        {
            return Result<provisioning::MachineInstallPolicy>::failure(std::move(*error));
        }

        auto source = provisioning::read_machine_install_profile(*decoded.value_if());
        if (auto *error = source.error_if())
        {
            return Result<provisioning::MachineInstallPolicy>::failure(std::move(*error));
        }

        auto parsed = parse_host_profile(*source.value_if());
        if (auto *error = parsed.error_if())
        {
            return Result<provisioning::MachineInstallPolicy>::failure(std::move(*error));
        }

        return Result<provisioning::MachineInstallPolicy>::success(
            std::move(parsed.value_if()->machine_install));
    }

  private:
    const char *profile_path;
    std::optional<HostProfile> profile;
};

inline constexpr auto secret_denied = "Operator profile denies the selected secret consumer";
inline constexpr auto secret_unavailable = "Secret retrieval failed or the secret provider is unavailable";

inline std::optional<fs::path> operator_file(std::string_view name, const fs::path &checkout)
{
    const auto requested = platform::path_from_utf8(name);
    if (!requested || !requested.value_if()->is_absolute())
    {
        return {};
    }

    std::error_code error;
    const auto resolved = fs::canonical(*requested.value_if(), error);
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

struct SecretInvocation
{
    fs::path python;
    fs::path worker;
    SecretGrant grant;
};

inline Result<const SecretGrant *> verify_secret_grant(const auto &access, const fs::path &actual,
                                                       std::string_view workflow, size_t index,
                                                       const SecretBinding &binding)
{
    const auto store = access.stores.find(binding.store);
    if (store == access.stores.end() || store->second.provider != binding.provider)
    {
        return Result<const SecretGrant *>::failure({ErrorCode::InvalidInput, secret_denied});
    }

    const auto entry = store->second.grants.find(binding.name);
    if (entry == store->second.grants.end())
    {
        return Result<const SecretGrant *>::failure({ErrorCode::InvalidInput, secret_denied});
    }

    const auto &grant = entry->second;
    const auto expected = platform::path_from_utf8(grant.definition);
    std::error_code error;
    if (grant.workflow != workflow || grant.step != std::to_string(index) || !expected ||
        !expected.value_if()->is_absolute() || fs::canonical(*expected.value_if(), error) != actual || error)
    {
        return Result<const SecretGrant *>::failure({ErrorCode::InvalidInput, secret_denied});
    }

    return Result<const SecretGrant *>::success(&grant);
}

inline Result<SecretInvocation> secret_invocation(const OperatorProfile &profile, const fs::path &definition,
                                                  std::string_view workflow, size_t index,
                                                  const SecretBinding &binding)
{
    std::error_code status;
    const auto actual = fs::canonical(definition, status);
    if (status)
    {
        return Result<SecretInvocation>::failure(
            {ErrorCode::IoFailure, fs::filesystem_error("canonical", definition, status).what()});
    }

    const auto checkout = actual.parent_path();
    const auto profile_path = platform::environment_bytes(profile_environment);
    if (!profile_path || !operator_file(*profile_path, checkout))
    {
        return Result<SecretInvocation>::failure({ErrorCode::InvalidInput, secret_denied});
    }

    auto loaded = profile.current();
    if (auto *error = loaded.error_if())
    {
        return Result<SecretInvocation>::failure(std::move(*error));
    }

    const auto &config = *loaded.value_if();
    if (!config || !config->secrets || !config->effects.contains("read_secret"))
    {
        return Result<SecretInvocation>::failure({ErrorCode::InvalidInput, secret_denied});
    }

    const auto &access = *config->secrets;
    auto grant = verify_secret_grant(access, actual, workflow, index, binding);
    if (auto *error = grant.error_if())
    {
        return Result<SecretInvocation>::failure(std::move(*error));
    }

    const auto python = operator_file(access.python, checkout);
    const auto worker = operator_file(access.worker, checkout);
    if (!python || !worker || (current_host_target() == HostTarget::Windows && python->extension() != ".exe"))
    {
        return Result<SecretInvocation>::failure({ErrorCode::InvalidInput, secret_denied});
    }

    return Result<SecretInvocation>::success(SecretInvocation{*python, *worker, **grant.value_if()});
}

inline Result<int> run_secret_worker(const platform::ProcessRequest &request)
{
    auto result = platform::run_process(request);
    if (const auto *error = result.error_if())
    {
        return Result<int>::failure(
            {error->code == ErrorCode::Cancelled ? error->code : ErrorCode::DependencyFailure,
             secret_unavailable});
    }

    return result;
}

inline Result<int> consume_secret(const OperatorProfile &profile, const fs::path &definition,
                                  std::string_view workflow, size_t index, const SecretBinding &binding,
                                  const platform::ProcessContext &context)
{
    auto prepared = secret_invocation(profile, definition, workflow, index, binding);
    if (auto *error = prepared.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    const auto &invocation = *prepared.value_if();
    const auto &grant = invocation.grant;
    std::error_code fs_status;
    const auto checkout = fs::canonical(definition, fs_status).parent_path();
    if (fs_status)
    {
        return Result<int>::failure(
            {ErrorCode::IoFailure, fs::filesystem_error("canonical", definition, fs_status).what()});
    }

    const auto consumer = operator_file(grant.consumer, checkout);
    if (!consumer || (current_host_target() == HostTarget::Windows && consumer->extension() != ".exe"))
    {
        return Result<int>::failure({ErrorCode::InvalidInput, secret_denied});
    }

    const auto worker_name = platform::path_to_utf8(invocation.worker);
    const auto consumer_name = platform::path_to_utf8(*consumer);
    if (!worker_name || !consumer_name)
    {
        return Result<int>::failure({ErrorCode::IoFailure, secret_unavailable});
    }

    const auto working_directory =
        current_host_target() == HostTarget::Windows ? invocation.worker.parent_path() : fs::path{};
    const std::vector<std::string> arguments{"-I",
                                             "-B",
                                             *worker_name.value_if(),
                                             std::string(secret_provider_name(binding.provider)),
                                             grant.scope,
                                             grant.identifier,
                                             grant.version,
                                             grant.identity,
                                             *consumer_name.value_if()};
    auto ran = run_secret_worker({invocation.python,
                                  arguments,
                                  {{}, context.cancelled},
                                  {},
                                  working_directory,
                                  {},
                                  {},
                                  platform::ProcessOutput::Discard});
    if (auto *error = ran.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    constexpr int worker_consumer_failure = 3;
    if (*ran.value_if() == worker_consumer_failure)
    {
        return Result<int>::failure({ErrorCode::DependencyFailure, "The approved secret consumer failed"});
    }

    if (*ran.value_if() != 0)
    {
        return Result<int>::failure({ErrorCode::DependencyFailure, secret_unavailable});
    }

    return ran;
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

inline Result<void> private_credential(const SecretInvocation &invocation, SecretProvider provider,
                                       std::string_view mode, PrivateCredentialResponse &response,
                                       const platform::ProcessContext &context)
{
    const auto worker = platform::path_to_utf8(invocation.worker);
    if (!worker)
    {
        return Result<void>::failure({ErrorCode::IoFailure, secret_unavailable});
    }

    const auto &grant = invocation.grant;
    constexpr unsigned secret_timeout_ms = 60000;
    const std::vector<std::string> arguments{"-I",
                                             "-B",
                                             *worker.value_if(),
                                             std::string(mode),
                                             std::string(secret_provider_name(provider)),
                                             grant.scope,
                                             grant.identifier,
                                             grant.version,
                                             grant.identity};
    auto ran = run_secret_worker({invocation.python,
                                  arguments,
                                  {{}, context.cancelled},
                                  {},
                                  invocation.worker.parent_path(),
                                  std::chrono::milliseconds(secret_timeout_ms),
                                  {},
                                  platform::ProcessOutput::Discard,
                                  std::as_writable_bytes(std::span(response.value))});
    if (auto *error = ran.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*ran.value_if() != 0)
    {
        return Result<void>::failure({ErrorCode::DependencyFailure, secret_unavailable});
    }

    if (context.cancelled && context.cancelled())
    {
        return Result<void>::failure({ErrorCode::Cancelled, "Run cancelled"});
    }

    return Result<void>::success();
}

inline Result<std::unique_ptr<platform::NetworkLogon>> logon_smb(const OperatorProfile &profile,
                                                                 const fs::path &definition,
                                                                 std::string_view workflow, size_t index,
                                                                 const SecretBinding &binding,
                                                                 const platform::ProcessContext &context)
{
    auto invocation = secret_invocation(profile, definition, workflow, index, binding);
    if (auto *error = invocation.error_if())
    {
        return Result<std::unique_ptr<platform::NetworkLogon>>::failure(std::move(*error));
    }

    if (invocation.value_if()->grant.consumer != smb_secret_consumer)
    {
        return Result<std::unique_ptr<platform::NetworkLogon>>::failure(
            {ErrorCode::InvalidInput, secret_denied});
    }

    PrivateCredentialResponse response;
    auto credential =
        private_credential(*invocation.value_if(), binding.provider, "--smb", response, context);
    if (auto *error = credential.error_if())
    {
        return Result<std::unique_ptr<platform::NetworkLogon>>::failure(std::move(*error));
    }

    return platform::start_network_logon(response.value);
}
} // namespace dh::production
