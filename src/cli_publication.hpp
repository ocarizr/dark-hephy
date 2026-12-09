#pragma once
#include "artifacts.hpp"
#include "language.hpp"
#include "paths.hpp"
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

inline Destinations publication_destinations(const fs::path &base, const Definition &file,
                                             const char *profile_path, const ResolvedPlan *plan = nullptr,
                                             bool running = false)
{
    // An explicit check has no selected workflow and inspects every declared store.
    std::set<std::string> names;
    if (plan)
    {
        for (const auto &step : plan->steps())
        {
            if (step.publish)
            {
                names.insert(step.publish->store);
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

    std::optional<PublicationProfile> profile;
    if (profile_path)
    {
        const auto path = from_utf8(profile_path);
        if (!path.is_absolute())
        {
            throw std::invalid_argument("DARKHEPHY_PROFILE must be an absolute file path");
        }

        std::ifstream stream(path, std::ios::binary);
        if (!stream)
        {
            throw std::invalid_argument("Cannot open the operator publication profile");
        }

        const std::string source{std::istreambuf_iterator<char>(stream), {}};
        profile = parse_publication_profile(source);
        if (running && (!profile->effects.contains("read") || !profile->effects.contains("write_scratch")))
        {
            throw std::invalid_argument(
                "Publishing workflows require read and write_scratch in the operator profile");
        }
    }

    Destinations result;
    for (const auto &name : names)
    {
        const auto &store = file.stores.at(name);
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

        auto path = artifacts::resolve_destination(base, root, store.path.value);
        if (artifacts::contains_path(path, base) || artifacts::contains_path(base / ".git", path) ||
            artifacts::contains_path(base / state_directory, path))
        {
            throw std::invalid_argument("Artifact store overlaps the definition or reserved state: " + name);
        }

        for (const auto &[other, destination] : result)
        {
            if (artifacts::contains_path(destination, path) || artifacts::contains_path(path, destination))
            {
                throw std::invalid_argument("Overlapping artifact stores: " + other + " and " + name);
            }
        }

        result.emplace(name, std::move(path));
    }

    return result;
}

} // namespace dh::cli
