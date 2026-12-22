#pragma once
#include <algorithm>
#include <charconv>
#include <darkhephy/artifacts/contracts/package_options.hpp>
#include <map>
#include <string>
#include <string_view>

namespace dh::artifacts
{
inline constexpr std::string_view http_provider = "http";
inline constexpr std::string_view perforce_provider = "perforce";

enum class UgsChannel
{
    Live,
    Preview,
};

inline constexpr std::string_view ugs_zip_name(UgsChannel channel)
{
    return channel == UgsChannel::Live ? "Release.zip" : "UnstableRelease.zip";
}

inline bool valid_depot_path(std::string_view path)
{
    if (!path.starts_with("//") || path.size() > 230)
    {
        return false;
    }

    constexpr std::string_view characters =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-./";
    path.remove_prefix(2);
    if (path.find('/') == path.npos || path.find_first_not_of(characters) != path.npos)
    {
        return false;
    }

    for (;;)
    {
        const auto slash = path.find('/');
        const auto component = path.substr(0, slash);
        if (component.empty() || component.front() == '.' || component.ends_with('.') ||
            component.find("...") != component.npos)
        {
            return false;
        }

        if (slash == path.npos)
        {
            return true;
        }

        path.remove_prefix(slash + 1);
    }
}

enum class HttpMethod
{
    Post,
    Put,
};

using HttpHeaders = std::map<std::string, std::string, std::less<>>;

struct HttpOptions
{
    std::string endpoint;
    HttpMethod method = HttpMethod::Post;
    HttpHeaders headers{};
    std::string file_field;
    std::string metadata_field = "metadata";
    std::string digest_header = "X-Artifact-Sha256";
    std::string size_header = "X-Artifact-Size";
    bool json = false;
    bool operator==(const HttpOptions &) const = default;
};

inline constexpr std::string_view http_name_characters =
    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_";

inline bool valid_http_field(std::string_view value)
{
    return !value.empty() && value.size() <= 100 &&
           value.find_first_not_of(http_name_characters) == std::string_view::npos;
}

inline bool valid_custom_header(std::string_view name, std::string_view value)
{
    constexpr std::string_view custom_header_characters = "abcdefghijklmnopqrstuvwxyz0123456789-";
    return name.starts_with("x-") && name.size() > 2 && name.size() <= 100 &&
           !name.starts_with("x-forwarded") && !name.starts_with("x-original") &&
           !name.starts_with("x-rewrite") && name != "x-http-method-override" && name != "x-http-method" &&
           name != "x-method-override" &&
           name.find_first_not_of(custom_header_characters) == std::string_view::npos && !value.empty() &&
           value.size() <= 4096 &&
           std::ranges::all_of(value, [](unsigned char c) { return c >= 32 && c <= 126; }) &&
           value.find('$') == std::string_view::npos;
}

namespace detail
{
inline bool valid_http_port(std::string_view port)
{
    unsigned number = 0;
    const auto [end, error] = std::from_chars(port.data(), port.data() + port.size(), number);
    return end == port.data() + port.size() && error == std::errc{} && number != 0 && number <= 65535 &&
           port.front() != '0';
}

inline bool valid_http_authority(std::string_view authority)
{
    const auto colon = authority.find(':');
    const auto host = authority.substr(0, colon);
    constexpr std::string_view host_characters = "abcdefghijklmnopqrstuvwxyz0123456789.-";
    if (host.empty() || host.find_first_not_of(host_characters) != std::string_view::npos ||
        host.starts_with('.') || host.ends_with('.') || host.find("..") != std::string_view::npos)
    {
        return false;
    }

    return colon == std::string_view::npos || valid_http_port(authority.substr(colon + 1));
}

inline bool valid_http_path(std::string_view path)
{
    constexpr std::string_view path_characters =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.~/";
    return path.find_first_not_of(path_characters) == std::string_view::npos &&
           path.find("..") == std::string_view::npos && path.find("//") == std::string_view::npos &&
           path.find("/./") == std::string_view::npos && !path.ends_with("/.");
}

} // namespace detail

inline bool valid_http_endpoint(std::string_view value, bool allow_loopback = false)
{
    constexpr std::string_view https = "https://";
    constexpr std::string_view loopback = "http://127.0.0.1:";
    const bool secure = value.starts_with(https);
    if (value.size() > 2048 || (!secure && (!allow_loopback || !value.starts_with(loopback))))
    {
        return false;
    }

    value.remove_prefix(secure ? https.size() : std::string_view("http://").size());
    const auto slash = value.find('/');
    const auto authority = value.substr(0, slash);
    return detail::valid_http_authority(authority) && slash != std::string_view::npos &&
           detail::valid_http_path(value.substr(slash));
}

inline constexpr std::string_view directory_provider = "directory";

enum class DirectoryTransfer
{
    Copy,
    Move,
};

struct ArchivePublication
{
    DirectoryTransfer transfer = DirectoryTransfer::Copy;
    bool latest = false;
    bool operator==(const ArchivePublication &) const = default;
};
} // namespace dh::artifacts
