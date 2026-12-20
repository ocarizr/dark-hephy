#include "artifact_products.hpp"
#include <algorithm>
#include <array>
#include <darkhephy/models/host_target.hpp>
#include <darkhephy/models/utf8.hpp>
#include <limits>
#include <stdexcept>

namespace dh::artifacts
{
namespace
{
bool reserved_device(std::string_view component)
{
    auto stem = std::string(component.substr(0, component.find('.')));
    while (stem.ends_with(' '))
    {
        stem.pop_back();
    }

    for (auto &c : stem)
    {
        if (c >= 'a' && c <= 'z')
        {
            c = static_cast<char>(c - 'a' + 'A');
        }
    }

    constexpr std::array<std::string_view, 6> devices{"CON", "PRN", "AUX", "NUL", "CONIN$", "CONOUT$"};
    if (std::ranges::find(devices, stem) != devices.end())
    {
        return true;
    }

    if (!stem.starts_with("COM") && !stem.starts_with("LPT"))
    {
        return false;
    }

    const auto suffix = std::string_view(stem).substr(3);
    return (suffix.size() == 1 && suffix.front() >= '0' && suffix.front() <= '9') || suffix == "\xc2\xb9" ||
           suffix == "\xc2\xb2" || suffix == "\xc2\xb3";
}

} // namespace

void validate_path_component(std::string_view name)
{
    if (name.empty() || name == "." || name == ".." || name.ends_with('.') || name.ends_with(' ') ||
        name.find_first_of("<>:\"/\\|?*") != std::string_view::npos ||
        std::ranges::any_of(name, [](unsigned char c) { return c < 32 || c == 127; }) ||
        reserved_device(name))
    {
        throw std::invalid_argument("Unsafe artifact path component: " + std::string(name));
    }

    if (current_host_target() == HostTarget::Windows &&
        (name.size() > static_cast<size_t>(std::numeric_limits<int>::max()) || invalid_utf8(name)))
    {
        throw std::invalid_argument("Invalid UTF-8 artifact path");
    }
}

void validate_logical_name(std::string_view name)
{
    try
    {
        validate_path_component(name);
    }
    catch (const std::invalid_argument &)
    {
        throw std::invalid_argument("Unsafe artifact name: expected a single portable filename stem");
    }

    if (invalid_utf8(name))
    {
        throw std::invalid_argument("Invalid UTF-8 in artifact name");
    }

    // UTF-8 encodes C1 control characters as C2 80 through C2 9F.
    for (size_t byte = name.find('\xc2'); byte != name.npos; byte = name.find('\xc2', byte + 1))
    {
        const auto next = static_cast<unsigned char>(name[byte + 1]);
        if (next >= 0x80 && next <= 0x9f)
        {
            throw std::invalid_argument("Control character in artifact name");
        }
    }

    if (name.find("${") != name.npos)
    {
        throw std::invalid_argument("Unresolved interpolation in artifact name");
    }
}

std::string zip_filename(std::string_view stem)
{
    validate_logical_name(stem);
    return std::string(stem) + ".zip";
}
} // namespace dh::artifacts
