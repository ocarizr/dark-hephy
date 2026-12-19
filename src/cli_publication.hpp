#pragma once
#include "artifacts.hpp"
#include "language.hpp"
#include "paths.hpp"
#include "provisioning.hpp"
#include "workflow.hpp"
#include <algorithm>
#include <fstream>
#include <iterator>
#include <set>
#include <stdexcept>

namespace dh::cli
{
namespace fs = std::filesystem;

inline constexpr auto state_directory = ".darkhephy";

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

inline constexpr auto profile_environment = "DARKHEPHY_PROFILE";
inline constexpr std::string_view smb_secret_consumer = "smb";
inline constexpr std::string_view http_secret_consumer = "http";

class OperatorProfile
{
  public:
    explicit OperatorProfile(const char *path) : profile_path(path)
    {
    }

    const HostProfile *get()
    {
        if (!profile && profile_path)
        {
            profile = current();
        }

        return profile ? &*profile : nullptr;
    }

    bool outside(const fs::path &checkout) const
    {
        return profile_path &&
               !artifacts::contains_physical_path(checkout, fs::canonical(from_utf8(profile_path)));
    }

    std::optional<HostProfile> current() const
    {
        if (!profile_path)
        {
            return {};
        }

        const auto path = from_utf8(profile_path);
        if (!path.is_absolute())
        {
            throw std::invalid_argument("DARKHEPHY_PROFILE must be an absolute file path");
        }

        std::ifstream stream(path, std::ios::binary);
        if (!stream)
        {
            throw std::invalid_argument("Cannot open the operator profile");
        }

        const std::string source{std::istreambuf_iterator<char>(stream), {}};
        return parse_host_profile(source);
    }

    provisioning::MachineInstallPolicy current_machine_install() const
    {
        if (!profile_path)
        {
            return {};
        }

        return parse_host_profile(provisioning::read_machine_install_profile(from_utf8(profile_path)))
            .machine_install;
    }

  private:
    const char *profile_path;
    std::optional<HostProfile> profile;
};

inline std::string http_metadata(const HttpBody &body, const artifacts::Manifest &manifest,
                                 PackageNamingRules naming = {})
{
    const auto &identity = manifest.origin.build.value();
    const PackageNamingEvidence context{.engine_version = identity.engine_build,
                                        .engine_display_name = naming.display_name};

    std::string result = "{";
    for (const auto &[key, property] : body)
    {
        if (result.size() > 1)
        {
            result += ',';
        }

        result += artifacts::json_string(key) + ':';
        if (const auto *variable = std::get_if<BuildContextVariable>(&property.value))
        {
            const auto value =
                build_context_value(*variable, manifest.origin.project.value(), identity, context);
            if (!value || value->empty())
            {
                throw std::runtime_error("Verified package is missing HTTP build context");
            }

            result += artifacts::json_string(*value);
            continue;
        }

        result += std::visit(
            []<typename T>(const T &value) -> std::string {
                if constexpr (std::is_same_v<T, std::string>)
                {
                    return artifacts::json_string(value);
                }
                else if constexpr (std::is_same_v<T, bool>)
                {
                    return value ? "true" : "false";
                }
                else if constexpr (std::is_same_v<T, std::int64_t>)
                {
                    return std::to_string(value);
                }
                else if constexpr (std::is_same_v<T, build::BuildRole>)
                {
                    return artifacts::json_string(build::role_name(value));
                }
                else if constexpr (std::is_same_v<T, build::BuildConfiguration>)
                {
                    return artifacts::json_string(build::configuration_name(value));
                }
                else if constexpr (std::is_same_v<T, build::TargetPlatform>)
                {
                    return artifacts::json_string(build::platform_name(value));
                }
                else
                {
                    throw std::logic_error("HTTP body contains an unresolved public value");
                }
            },
            std::get<VariableValue>(property.value));
    }

    return result + '}';
}

inline Destinations publication_destinations(const fs::path &definition, const Definition &file,
                                             OperatorProfile &operator_profile,
                                             const ResolvedPlan *plan = nullptr, bool running = false)
{
    const auto base = definition.parent_path().lexically_normal();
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

    if (names.empty())
    {
        return {};
    }

    const bool defer_destinations =
        running && plan && std::ranges::any_of(plan->steps(), [](const auto &step) {
            return step.package.content_policy.has_value();
        });
    const auto *profile = operator_profile.get();
    if (profile && running &&
        (!profile->effects.contains("read") || !profile->effects.contains("write_scratch")))
    {
        throw std::invalid_argument(
            "Publishing workflows require read and write_scratch in the operator profile");
    }

    Destinations result;
    result.defer_destination_access = defer_destinations;
    for (const auto &name : names)
    {
        const auto &store = file.stores.at(name);
        if (store.http)
        {
            const auto &http = *store.http;
            const auto denied = "Operator profile denies HTTP publication to store: " + name;
            if (!profile || !profile->effects.contains("publish") || !profile->http_stores.contains(name) ||
                !operator_profile.outside(base))
            {
                throw std::invalid_argument(denied);
            }

            const auto &grant = profile->http_stores.at(name);
            const auto method = http.options.method == artifacts::HttpMethod::Post ? "post" : "put";
            if (grant.endpoint != http.options.endpoint || grant.method != method ||
                grant.headers != http.options.headers ||
                grant.authorization != (http.authorization ? http.authorization->value : ""))
            {
                throw std::invalid_argument(denied);
            }

            if (http.authorization)
            {
                const auto &secret = file.secret_inputs.at(http.authorization->value);
                if (!profile->effects.contains("read_secret") || !profile->secrets ||
                    !profile->secrets->stores.contains(secret.value))
                {
                    throw std::invalid_argument(denied);
                }

                const auto &approved = profile->secrets->stores.at(secret.value);
                const auto entry = approved.grants.find(http.authorization->value);
                if (approved.provider != file.secret_stores.at(secret.value).value ||
                    entry == approved.grants.end() || entry->second.consumer != http_secret_consumer ||
                    !artifacts::contains_path(from_utf8(entry->second.definition), definition) ||
                    !artifacts::contains_path(definition, from_utf8(entry->second.definition)))
                {
                    throw std::invalid_argument(denied);
                }

                if (plan)
                {
                    const auto &steps = plan->steps();
                    for (size_t index = 0; index < steps.size(); ++index)
                    {
                        if (steps[index].publish && steps[index].publish->request.store == name &&
                            (entry->second.workflow != plan->workflow() ||
                             entry->second.step != std::to_string(index + 1)))
                        {
                            throw std::invalid_argument(denied);
                        }
                    }
                }
            }

            if (running)
            {
#ifndef _WIN32
                throw std::invalid_argument("HTTP artifact publication requires Windows");
#endif
                const auto root = from_utf8(grant.receipt_root);
                if (!root.is_absolute() ||
                    (!defer_destinations &&
                     (!fs::is_directory(root) || artifacts::contains_physical_path(base, root) ||
                      artifacts::contains_physical_path(root, base))))
                {
                    throw std::invalid_argument("HTTP publication requires an existing operator receiptRoot");
                }
            }

            result.http.emplace(name, grant);
            continue;
        }

        if (unbound(store.path.source))
        {
            continue;
        }

        auto root = base;
        if (profile)
        {
            const auto allowed = profile->allowed_roots.find(name);
            if (!profile->effects.contains("publish") || allowed == profile->allowed_roots.end())
            {
                throw std::invalid_argument("Operator profile denies publication to store: " + name);
            }

            root = from_utf8(allowed->second);
            if (!root.is_absolute())
            {
                throw std::invalid_argument("The allowedRoot must be absolute for store: " + name);
            }
        }

        try
        {
            const auto granted = profile && profile->smb_credentials.contains(name);
            if (store.credential)
            {
#ifndef _WIN32
                throw std::invalid_argument("Explicit SMB credentials require Windows");
#endif
                if (!granted || profile->smb_credentials.at(name) != store.credential->value ||
                    !profile->effects.contains("read_secret") || !profile->secrets)
                {
                    throw std::invalid_argument("Operator profile denies SMB authentication to store: " +
                                                name);
                }

                const auto secret = file.secret_inputs.find(store.credential->value);
                const auto &stores = profile->secrets->stores;
                if (secret == file.secret_inputs.end() || !stores.contains(secret->second.value))
                {
                    throw std::invalid_argument("Operator profile denies the selected SMB secret consumer");
                }

                const auto &secret_store = stores.at(secret->second.value);
                const auto grant = secret_store.grants.find(secret->first);
                if (secret_store.provider != file.secret_stores.at(secret->second.value).value ||
                    grant == secret_store.grants.end() || grant->second.consumer != smb_secret_consumer ||
                    !artifacts::contains_path(from_utf8(grant->second.definition).make_preferred(),
                                              definition) ||
                    !artifacts::contains_path(definition,
                                              from_utf8(grant->second.definition).make_preferred()))
                {
                    throw std::invalid_argument("Operator profile denies the selected SMB secret consumer");
                }

                if (plan)
                {
                    const auto &steps = plan->steps();
                    for (size_t index = 0; index < steps.size(); ++index)
                    {
                        if (steps[index].publish && steps[index].publish->request.store == name &&
                            (grant->second.workflow != plan->workflow() ||
                             grant->second.step != std::to_string(index + 1)))
                        {
                            throw std::invalid_argument(
                                "Operator profile denies SMB authentication at the selected step");
                        }
                    }
                }

                if (!store.path.value.starts_with("//") ||
                    !profile->allowed_roots.at(name).starts_with("//") || root.relative_path().empty())
                {
                    throw std::invalid_argument(
                        "Explicit SMB credentials require a UNC share and allowedRoot");
                }
            }
            else if (granted)
            {
                throw std::invalid_argument("Operator profile requires SMB authentication for store: " +
                                            name);
            }

            // A policy-qualified publication may only inspect destination paths after the package passes.
            // Authenticated shares always use the isolated network logon for physical inspection.
            const bool lexical = store.credential || defer_destinations;
            auto path = lexical ? artifacts::authorize_destination(base, root, store.path.value)
                                : artifacts::resolve_destination(base, root, store.path.value);
            if (defer_destinations && !store.credential)
            {
                result.deferred_directory_roots.emplace(name, root);
            }

            const auto contains = lexical ? artifacts::contains_path : artifacts::contains_physical_path;
            if (contains(path, base) || contains(base / ".git", path) ||
                contains(base / state_directory, path))
            {
                throw std::invalid_argument("Artifact store overlaps the definition or reserved state: " +
                                            name);
            }

            for (const auto &[other, destination] : result.directories)
            {
                const auto overlap = lexical || file.stores.at(other).credential
                                         ? artifacts::contains_path
                                         : artifacts::contains_physical_path;
                if (overlap(destination, path) || overlap(path, destination))
                {
                    throw std::invalid_argument("Overlapping artifact stores: " + other + " and " + name);
                }
            }

            result.directories.emplace(name, std::move(path));
        }
        catch (const std::invalid_argument &error)
        {
            if (store.path.source.token == SourceToken::StringTemplate ||
                store.path.source.token == SourceToken::VariableReference)
            {
                throw std::invalid_argument(path_utf8(definition) + ": " +
                                            at_source(store.path.source, error.what()));
            }

            throw;
        }
    }

    return result;
}

} // namespace dh::cli

namespace dh::cli::planning
{
inline StorePlanningFacts describe_store(const StoreResource &store)
{
    StorePlanningFacts facts;
    facts.supported = store.provider.value == artifacts::directory_provider || store.http ||
                      store.provider.value == artifacts::perforce_provider;
    facts.uses_archive_producer = store.provider.value == artifacts::perforce_provider;
    facts.archive = store.archive;
    if (store.credential)
    {
        facts.access_credential = &*store.credential;
    }

    if (store.http)
    {
        facts.archive_requirement = "HTTP publication requires archive = zip";
        if (store.http->authorization)
        {
            facts.request_credential = &*store.http->authorization;
        }
    }
    else if (store.archive != artifacts::ArchivePublication{} || store.credential)
    {
        facts.archive_requirement =
            "directory transfer = move, latest = true or credential requires archive publication";
    }

    return facts;
}

inline EditorBundleSelection select_editor_bundle(const Definition &file, std::span<const Step> steps,
                                                  size_t index, HostTarget host)
{
    const auto &bundle = steps[index];
    const auto prior = steps.first(index);
    const auto producer = std::ranges::find_if(prior.rbegin(), prior.rend(), [](const auto &step) {
        return step.operation == Operation::Build || step.operation == Operation::BuildEditor ||
               step.operation == Operation::EditorBundle;
    });
    if (!bundle.editor_bundle || file.edition != DefinitionEdition::Format2 ||
        file.engine.provider != "unreal" || host != HostTarget::Windows || producer == prior.rend() ||
        producer->operation != Operation::Build || prior.front().operation == Operation::Setup)
    {
        throw std::invalid_argument(
            at_source(bundle.source, "UGS bundles require a preceding Windows Development Unreal Editor "
                                     "build without in-place setup"));
    }

    const auto variant = bind_build_request(*producer, host);
    if (variant.role != build::BuildRole::Editor ||
        variant.configuration != build::BuildConfiguration::Development)
    {
        throw std::invalid_argument(at_source(
            bundle.source, "UGS bundles require a preceding Windows Development Unreal Editor build"));
    }

    if (bundle.editor_bundle->name)
    {
        artifacts::validate_logical_name(bundle.editor_bundle->name->value);
    }

    const auto name = bundle.editor_bundle->name ? bundle.editor_bundle->name->value
                                                 : artifacts::project_stem(file.engine.project) + "-Editor";
    return {static_cast<size_t>(std::distance(producer, prior.rend())), name,
            "UGS editor target qualification is unavailable", "UGS game target qualification is unavailable"};
}

inline ArchiveBinding bind_archive(const Definition &file, std::span<const Step> steps, size_t index,
                                   HostTarget host, const std::string &store_name)
{
    const auto &step = steps[index];
    if (host != HostTarget::Windows || file.edition != DefinitionEdition::Format2 || step.publish_archive ||
        index == 0)
    {
        throw std::invalid_argument(
            at_source(step.source, "Perforce publish requires a preceding verified UGS archive on Windows"));
    }

    const auto &producer = steps[index - 1];
    const auto &path = file.stores.at(store_name).path.value;
    if (producer.editor_bundle)
    {
        const auto name = producer.editor_bundle->name
                              ? producer.editor_bundle->name->value
                              : artifacts::project_stem(file.engine.project) + "-Editor";
        if (path.ends_with('/' + artifacts::zip_filename(name)))
        {
            return {store_name, path, index};
        }
    }
    else if (producer.ugs_update && !path.ends_with(".zip"))
    {
        const auto destination = path + '/' + std::string(artifacts::ugs_zip_name(*producer.ugs_update));
        if (artifacts::valid_depot_path(destination))
        {
            return {store_name, destination, index};
        }
    }

    throw std::invalid_argument(at_source(
        step.source, "Perforce store path does not match its preceding Editor ZIP or UGS update base"));
}

inline void validate_independent_archive(const Definition &file, std::span<const Step> steps, size_t index,
                                         HostTarget host)
{
    const auto &step = steps[index];
    if (index != 0 || host != HostTarget::Windows || file.engine.provider != "unreal" || !step.ugs_update ||
        steps.size() > 2 ||
        (steps.size() == 2 &&
         (steps.back().operation != Operation::Publish || !steps.back().publish_to ||
          !file.stores.contains(steps.back().publish_to->value) ||
          file.stores.at(steps.back().publish_to->value).provider.value != artifacts::perforce_provider)))
    {
        throw std::invalid_argument(
            at_source(step.source, "ugs_update requires an independent Windows Unreal workflow with "
                                   "optional Perforce publication"));
    }
}

inline constexpr PlanningPolicy policy{describe_store, select_editor_bundle, validate_independent_archive,
                                       bind_archive};
} // namespace dh::cli::planning
