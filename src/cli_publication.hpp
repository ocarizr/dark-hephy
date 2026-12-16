#pragma once
#include "artifacts.hpp"
#include "language.hpp"
#include "paths.hpp"
#include "provisioning.hpp"
#include "workflow.hpp"
#include <fstream>
#include <iterator>
#include <set>
#include <stdexcept>

namespace dh::cli
{
namespace fs = std::filesystem;

inline constexpr auto state_directory = ".darkhephy";

using Destinations = std::map<std::string, fs::path, std::less<>>;

inline constexpr auto profile_environment = "DARKHEPHY_PROFILE";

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
            names.insert(name);
        }
    }

    if (names.empty())
    {
        return {};
    }

    const auto *profile = operator_profile.get();
    if (profile && running &&
        (!profile->effects.contains("read") || !profile->effects.contains("write_scratch")))
    {
        throw std::invalid_argument(
            "Publishing workflows require read and write_scratch in the operator profile");
    }

    Destinations result;
    for (const auto &name : names)
    {
        const auto &store = file.stores.at(name);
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
            auto path = artifacts::resolve_destination(base, root, store.path.value);
            if (artifacts::contains_physical_path(path, base) ||
                artifacts::contains_physical_path(base / ".git", path) ||
                artifacts::contains_physical_path(base / state_directory, path))
            {
                throw std::invalid_argument("Artifact store overlaps the definition or reserved state: " +
                                            name);
            }

            for (const auto &[other, destination] : result)
            {
                if (artifacts::contains_physical_path(destination, path) ||
                    artifacts::contains_physical_path(path, destination))
                {
                    throw std::invalid_argument("Overlapping artifact stores: " + other + " and " + name);
                }
            }

            result.emplace(name, std::move(path));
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
