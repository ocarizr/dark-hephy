#pragma once

#include <algorithm>
#include <unreal/package_evidence.hpp>

namespace dh::unreal_detail
{
inline constexpr std::string_view staged_mount = "../../../";

inline std::string normalize_path(std::string_view text)
{
    std::string path(text);
    std::replace(path.begin(), path.end(), '\\', '/');
    return path;
}

inline bool safe_relative_entry(std::string_view path)
{
    if (path.empty() || path.ends_with('/') || path.find_first_of(":*?\"<>|") != path.npos ||
        std::ranges::any_of(path, [](unsigned char c) { return c < 32; }))
    {
        return false;
    }

    while (true)
    {
        const auto split = path.find('/');
        const auto part = path.substr(0, split);
        if (part.empty() || part.ends_with('.') || part.ends_with(' '))
        {
            return false;
        }

        if (split == path.npos)
        {
            return true;
        }

        path.remove_prefix(split + 1);
    }
}

inline Result<std::string> staged_package_id(std::string_view path, std::string_view project)
{
    constexpr std::string_view content = "/content/";
    const auto folder = path.find('/');
    const auto owner = path.substr(0, folder);
    if (folder != path.npos && (owner == "engine" || owner == project))
    {
        if (path.substr(folder).starts_with(content))
        {
            return dh::package_id(std::string(owner == "engine" ? "/engine/" : "/game/") +
                                  std::string(path.substr(folder + content.size())));
        }

        constexpr std::string_view plugins = "/plugins/";
        if (path.substr(folder).starts_with(plugins))
        {
            const auto start = folder + plugins.size();
            const auto index = path.find(content, start);
            if (index != path.npos)
            {
                const auto dirs = path.substr(start, index - start);
                const auto root = dirs.substr(dirs.rfind('/') + 1);
                if (!root.empty() && root != "game" && root != "engine" && root != "script")
                {
                    return dh::package_id("/" + std::string(root) + "/" +
                                          std::string(path.substr(index + content.size())));
                }
            }
        }
    }

    return Result<std::string>::failure(
        {ErrorCode::DependencyFailure, "Unrecognized staged Unreal package mount: " + std::string(path)});
}

} // namespace dh::unreal_detail
