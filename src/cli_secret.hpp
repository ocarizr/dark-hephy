#pragma once

#include "cli_publication.hpp"
#include "unreal_detail.hpp"
#include <cstdlib>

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
    if (error || !fs::is_regular_file(resolved, error) || artifacts::contains_path(checkout, resolved))
    {
        return {};
    }

    return resolved;
}

inline int consume_secret(const OperatorProfile &profile, const fs::path &definition,
                          std::string_view workflow, size_t index, const SecretBinding &binding,
                          const UnrealProcessContext &context)
{
    constexpr auto denied = "Operator profile denies the selected secret consumer";
    constexpr auto unavailable = "Secret retrieval failed or the secret provider is unavailable";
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
    const auto consumer = operator_file(grant.consumer, checkout);
    if (!python || !worker || !consumer)
    {
        throw std::invalid_argument(denied);
    }

#ifdef _WIN32
    if (python->extension() != L".exe" || consumer->extension() != L".exe")
    {
        throw std::invalid_argument(denied);
    }
#endif

    constexpr int worker_consumer_failure = 3;
    int status;
    try
    {
        fs::path working_directory;
#ifdef _WIN32
        working_directory = worker->parent_path();
#endif
        status = unreal_detail::launch(
            *python,
            {"-I", "-B", path_utf8(*worker), std::string(secret_provider_name(binding.provider)), grant.scope,
             grant.identifier, grant.version, grant.identity, path_utf8(*consumer)},
            {{}, context.cancelled}, {}, 0, working_directory, {}, unreal_detail::ProcessOutput::Discard);
    }
    catch (const std::exception &)
    {
        throw std::runtime_error(unavailable);
    }

    if (status == worker_consumer_failure)
    {
        throw std::runtime_error("The approved secret consumer failed");
    }

    if (status != 0)
    {
        throw std::runtime_error(unavailable);
    }

    return status;
}
} // namespace dh::cli
