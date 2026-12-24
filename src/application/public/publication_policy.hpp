#pragma once
#include <algorithm>
#include <application/secret_access.hpp>
#include <artifacts/publication_compatibility.hpp>
#include <language/definition_binding.hpp>
#include <platform_contracts/paths.hpp>
#include <provisioning/preparation.hpp>
#include <result/result.hpp>
#include <set>
#include <workflow/planning.hpp>

namespace dh::production
{
namespace fs = std::filesystem;

inline constexpr auto state_directory = ".darkhephy";

inline Result<bool> path_contains(const fs::path &root, const fs::path &candidate, bool lexical)
{
    return lexical ? Result<bool>::success(artifacts::contains_path(root, candidate))
                   : artifacts::contains_physical_path(root, candidate);
}

inline Result<bool> paths_overlap(const fs::path &left, const fs::path &right, bool lexical = false)
{
    auto contains = path_contains(left, right, lexical);
    if (!contains || *contains.value_if())
    {
        return contains;
    }

    return path_contains(right, left, lexical);
}

inline Result<bool> overlaps_reserved_directory(const fs::path &path, const fs::path &base,
                                                bool lexical = false)
{
    auto contains = path_contains(path, base, lexical);
    if (!contains || *contains.value_if())
    {
        return contains;
    }

    auto git = path_contains(base / ".git", path, lexical);
    if (!git || *git.value_if())
    {
        return git;
    }

    return path_contains(base / state_directory, path, lexical);
}

struct Destinations
{
    std::map<std::string, fs::path, std::less<>> directories;
    std::map<std::string, HttpGrant, std::less<>> http;
    std::map<std::string, fs::path, std::less<>> deferred_directory_roots;
    bool defer_destination_access = false;

    bool is_http(std::string_view store) const
    {
        return http.contains(store);
    }

    bool operator==(const Destinations &) const = default;
};

inline std::set<std::string> selected_stores(const Definition &file, const ResolvedPlan *plan)
{
    // An explicit check has no selected workflow and inspects every declared store.
    std::set<std::string> names;
    if (plan)
    {
        for (const auto &step : plan->steps())
        {
            if (step.publish)
            {
                names.insert(step.publish->request.store);
            }
        }
    }
    else
    {
        for (const auto &[name, store] : file.stores)
        {
            if (store.provider.value != artifacts::perforce_provider)
            {
                names.insert(name);
            }
        }
    }

    return names;
}

class PublicationAuthorization
{
  public:
    PublicationAuthorization(const fs::path &definition, const Definition &file,
                             const OperatorProfile &operator_profile, const ResolvedPlan *plan, bool running,
                             const HostProfile *profile)
        : definition(definition), file(file), operator_profile(operator_profile), plan(plan),
          running(running), profile(profile), base(definition.parent_path().lexically_normal()),
          defer_destinations(running && plan && std::ranges::any_of(plan->steps(), [](const auto &step) {
                                 return step.package.content_policy.has_value();
                             }))
    {
    }

    Result<Destinations> destinations(const std::set<std::string> &names) const
    {
        Destinations result;
        result.defer_destination_access = defer_destinations;
        for (const auto &name : names)
        {
            const auto store = file.stores.find(name);
            if (store == file.stores.end())
            {
                return Result<Destinations>::failure(
                    {ErrorCode::InvalidState, "Missing planned artifact store: " + name});
            }

            if (store->second.http)
            {
                auto grant = authorize_http(store->second, name);
                if (auto *error = grant.error_if())
                {
                    return Result<Destinations>::failure(std::move(*error));
                }

                result.http.emplace(name, std::move(*grant.value_if()));
            }
            else if (!unbound(store->second.path.source))
            {
                auto authorized = authorize_directory(store->second, name, result);
                if (auto *error = authorized.error_if())
                {
                    return Result<Destinations>::failure(std::move(*error));
                }
            }
        }

        return Result<Destinations>::success(std::move(result));
    }

  private:
    Result<void> verify_step_scope(const std::string &name, const auto &grant,
                                   const std::string &denied) const
    {
        if (!plan)
        {
            return Result<void>::success();
        }

        size_t ordinal = 0;
        for (const auto &step : plan->steps())
        {
            ++ordinal;
            if (step.publish && step.publish->request.store == name &&
                (grant.workflow != plan->workflow() || grant.step != std::to_string(ordinal)))
            {
                return Result<void>::failure({ErrorCode::InvalidInput, denied});
            }
        }

        return Result<void>::success();
    }

    Result<void> authorize_secret(std::string_view input, const std::string &name, std::string_view consumer,
                                  const std::string &denied, const std::string &step_denied) const
    {
        const auto secret = file.secret_inputs.find(input);
        if (!profile->effects.contains("read_secret") || !profile->secrets ||
            secret == file.secret_inputs.end())
        {
            return Result<void>::failure({ErrorCode::InvalidInput, denied});
        }

        const auto &stores = profile->secrets->stores;
        const auto approved = stores.find(secret->second.value);
        const auto declared = file.secret_stores.find(secret->second.value);
        if (approved == stores.end() || declared == file.secret_stores.end() ||
            approved->second.provider != declared->second.value)
        {
            return Result<void>::failure({ErrorCode::InvalidInput, denied});
        }

        const auto entry = approved->second.grants.find(secret->first);
        if (entry == approved->second.grants.end() || entry->second.consumer != consumer)
        {
            return Result<void>::failure({ErrorCode::InvalidInput, denied});
        }

        auto bound = platform::path_from_utf8(entry->second.definition);
        if (auto *error = bound.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto expected = std::move(*bound.value_if());
        if (consumer == smb_secret_consumer)
        {
            expected.make_preferred();
        }

        if (!artifacts::contains_path(expected, definition) ||
            !artifacts::contains_path(definition, expected))
        {
            return Result<void>::failure({ErrorCode::InvalidInput, denied});
        }

        return verify_step_scope(name, entry->second, step_denied);
    }

    Result<void> verify_receipt_root(const HttpGrant &grant) const
    {
        if (current_host_target() != HostTarget::Windows)
        {
            return Result<void>::failure(
                {ErrorCode::InvalidInput, "HTTP artifact publication requires Windows"});
        }

        auto decoded = platform::path_from_utf8(grant.receipt_root);
        if (auto *error = decoded.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto &root = *decoded.value_if();
        constexpr auto denied = "HTTP publication requires an existing operator receiptRoot";
        if (!root.is_absolute())
        {
            return Result<void>::failure({ErrorCode::InvalidInput, denied});
        }

        if (defer_destinations)
        {
            return Result<void>::success();
        }

        std::error_code status;
        const auto directory = fs::is_directory(root, status);
        if (status && status != std::errc::no_such_file_or_directory)
        {
            return Result<void>::failure(
                {ErrorCode::IoFailure, fs::filesystem_error("status", root, status).what()});
        }

        if (!directory)
        {
            return Result<void>::failure({ErrorCode::InvalidInput, denied});
        }

        auto overlap = paths_overlap(base, root);
        if (auto *error = overlap.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        return *overlap.value_if() ? Result<void>::failure({ErrorCode::InvalidInput, denied})
                                   : Result<void>::success();
    }

    const HttpGrant *permitted_http_grant(const std::string &name) const
    {
        if (!profile || !profile->effects.contains("publish"))
        {
            return nullptr;
        }

        const auto found = profile->http_stores.find(name);
        return found != profile->http_stores.end() ? &found->second : nullptr;
    }

    Result<HttpGrant> authorize_http(const StoreResource &store, const std::string &name) const
    {
        const auto &http = *store.http;
        const auto denied = "Operator profile denies HTTP publication to store: " + name;
        const auto *approved = permitted_http_grant(name);
        if (!approved)
        {
            return Result<HttpGrant>::failure({ErrorCode::InvalidInput, denied});
        }

        auto outside = operator_profile.outside(base);
        if (auto *error = outside.error_if())
        {
            return Result<HttpGrant>::failure(std::move(*error));
        }

        const auto &grant = *approved;
        const auto method = http.options.method == artifacts::HttpMethod::Post ? "post" : "put";
        if (!*outside.value_if() || grant.endpoint != http.options.endpoint || grant.method != method ||
            grant.headers != http.options.headers ||
            grant.authorization != (http.authorization ? http.authorization->value : ""))
        {
            return Result<HttpGrant>::failure({ErrorCode::InvalidInput, denied});
        }

        if (http.authorization)
        {
            auto secret =
                authorize_secret(http.authorization->value, name, http_secret_consumer, denied, denied);
            if (auto *error = secret.error_if())
            {
                return Result<HttpGrant>::failure(std::move(*error));
            }
        }

        if (running)
        {
            auto root = verify_receipt_root(grant);
            if (auto *error = root.error_if())
            {
                return Result<HttpGrant>::failure(std::move(*error));
            }
        }

        return Result<HttpGrant>::success(grant);
    }

    Result<void> authorize_smb(const StoreResource &store, const std::string &name,
                               const fs::path &root) const
    {
        if (current_host_target() != HostTarget::Windows)
        {
            return Result<void>::failure(
                {ErrorCode::InvalidInput, "Explicit SMB credentials require Windows"});
        }

        if (!profile)
        {
            return Result<void>::failure(
                {ErrorCode::InvalidInput, "Operator profile denies SMB authentication to store: " + name});
        }

        const auto grant = profile->smb_credentials.find(name);
        if (grant == profile->smb_credentials.end() || grant->second != store.credential->value ||
            !profile->effects.contains("read_secret") || !profile->secrets)
        {
            return Result<void>::failure(
                {ErrorCode::InvalidInput, "Operator profile denies SMB authentication to store: " + name});
        }

        auto secret = authorize_secret(store.credential->value, name, smb_secret_consumer,
                                       "Operator profile denies the selected SMB secret consumer",
                                       "Operator profile denies SMB authentication at the selected step");
        if (auto *error = secret.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto allowed = profile->allowed_roots.find(name);
        if (!store.path.value.starts_with("//") || allowed == profile->allowed_roots.end() ||
            !allowed->second.starts_with("//") || root.relative_path().empty())
        {
            return Result<void>::failure(
                {ErrorCode::InvalidInput, "Explicit SMB credentials require a UNC share and allowedRoot"});
        }

        return Result<void>::success();
    }

    Result<void> resolve_directory(const StoreResource &store, const std::string &name, const fs::path &root,
                                   Destinations &result) const
    {
        // A policy-qualified publication may inspect destinations only after the package passes.
        // Authenticated shares use the isolated network logon for physical inspection.
        const bool lexical = store.credential || defer_destinations;
        auto resolved = lexical ? artifacts::authorize_destination(base, root, store.path.value)
                                : artifacts::resolve_destination(base, root, store.path.value);
        if (auto *error = resolved.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto &path = *resolved.value_if();
        if (defer_destinations && !store.credential)
        {
            result.deferred_directory_roots.emplace(name, root);
        }

        auto reserved = overlaps_reserved_directory(path, base, lexical);
        if (auto *error = reserved.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (*reserved.value_if())
        {
            return Result<void>::failure(
                {ErrorCode::InvalidInput,
                 "Artifact store overlaps the definition or reserved state: " + name});
        }

        for (const auto &[other, destination] : result.directories)
        {
            const auto prior = file.stores.find(other);
            const bool use_lexical = lexical || (prior != file.stores.end() && prior->second.credential);
            auto overlap = paths_overlap(destination, path, use_lexical);
            if (auto *error = overlap.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            if (*overlap.value_if())
            {
                return Result<void>::failure(
                    {ErrorCode::InvalidInput, "Overlapping artifact stores: " + other + " and " + name});
            }
        }

        result.directories.emplace(name, std::move(path));
        return Result<void>::success();
    }

    Result<void> authorize_directory_destination(const StoreResource &store, const std::string &name,
                                                 const fs::path &root, Destinations &result) const
    {
        if (store.credential)
        {
            auto authorized = authorize_smb(store, name, root);
            if (auto *error = authorized.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
        else if (profile && profile->smb_credentials.contains(name))
        {
            return Result<void>::failure(
                {ErrorCode::InvalidInput, "Operator profile requires SMB authentication for store: " + name});
        }

        return resolve_directory(store, name, root, result);
    }

    Result<void> authorize_directory(const StoreResource &store, const std::string &name,
                                     Destinations &result) const
    {
        auto root = base;
        if (profile)
        {
            const auto allowed = profile->allowed_roots.find(name);
            if (!profile->effects.contains("publish") || allowed == profile->allowed_roots.end())
            {
                return Result<void>::failure(
                    {ErrorCode::InvalidInput, "Operator profile denies publication to store: " + name});
            }

            auto decoded = platform::path_from_utf8(allowed->second);
            if (auto *error = decoded.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            root = std::move(*decoded.value_if());
            if (!root.is_absolute())
            {
                return Result<void>::failure(
                    {ErrorCode::InvalidInput, "The allowedRoot must be absolute for store: " + name});
            }
        }

        auto authorized = authorize_directory_destination(store, name, root, result);
        if (auto *failure = authorized.error_if();
            failure && failure->code == ErrorCode::InvalidInput &&
            (store.path.source.token == SourceToken::StringTemplate ||
             store.path.source.token == SourceToken::VariableReference))
        {
            auto display = platform::path_to_utf8(definition);
            if (auto *error = display.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            failure->message = *display.value_if() + ": " + at_source(store.path.source, failure->message);
        }

        return authorized;
    }

    const fs::path &definition;
    const Definition &file;
    const OperatorProfile &operator_profile;
    const ResolvedPlan *plan;
    bool running;
    const HostProfile *profile;
    fs::path base;
    bool defer_destinations;
};

inline Result<Destinations> publication_destinations(const fs::path &definition, const Definition &file,
                                                     OperatorProfile &operator_profile,
                                                     const ResolvedPlan *plan = nullptr, bool running = false)
{
    const auto names = selected_stores(file, plan);
    if (names.empty())
    {
        return Result<Destinations>::success();
    }

    auto loaded = operator_profile.get();
    if (auto *error = loaded.error_if())
    {
        return Result<Destinations>::failure(std::move(*error));
    }

    const auto *profile = *loaded.value_if();
    if (profile && running &&
        (!profile->effects.contains("read") || !profile->effects.contains("write_scratch")))
    {
        return Result<Destinations>::failure(
            {ErrorCode::InvalidInput,
             "Publishing workflows require read and write_scratch in the operator profile"});
    }

    return PublicationAuthorization(definition, file, operator_profile, plan, running, profile)
        .destinations(names);
}

} // namespace dh::production
