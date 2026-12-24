#include "manifest_encoding.hpp"
#include <algorithm>
#include <array>
#include <artifacts/contracts/file_readback.hpp>
#include <artifacts/models/products.hpp>
#include <filesystem>
#include <limits>
#include <models/json.hpp>
#include <models/utf8.hpp>
#include <stdexcept>
#include <type_traits>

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

bool is_digest(std::string_view text)
{
    return text.size() == sha256_text_length && text.find_first_not_of(lower_hex) == std::string_view::npos;
}

Result<void> validate_path_component(std::string_view name)
{
    if (name.empty() || name == "." || name == ".." || name.ends_with('.') || name.ends_with(' ') ||
        name.find_first_of("<>:\"/\\|?*") != std::string_view::npos ||
        std::ranges::any_of(name, [](unsigned char c) { return c < 32 || c == 127; }) ||
        reserved_device(name))
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, "Unsafe artifact path component: " + std::string(name)});
    }

    // The native wide-path conversion takes an int byte count and requires valid UTF-8.
    if constexpr (std::is_same_v<std::filesystem::path::value_type, wchar_t>)
    {
        if (name.size() > static_cast<size_t>(std::numeric_limits<int>::max()) || invalid_utf8(name))
        {
            return Result<void>::failure({ErrorCode::InvalidInput, "Invalid UTF-8 artifact path"});
        }
    }

    return Result<void>::success();
}

Result<void> validate_logical_name(std::string_view name)
{
    if (!validate_path_component(name))
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, "Unsafe artifact name: expected a single portable filename stem"});
    }

    if (invalid_utf8(name))
    {
        return Result<void>::failure({ErrorCode::InvalidInput, "Invalid UTF-8 in artifact name"});
    }

    // UTF-8 encodes C1 control characters as C2 80 through C2 9F.
    for (size_t byte = name.find('\xc2'); byte != name.npos; byte = name.find('\xc2', byte + 1))
    {
        const auto next = static_cast<unsigned char>(name[byte + 1]);
        if (next >= 0x80 && next <= 0x9f)
        {
            return Result<void>::failure({ErrorCode::InvalidInput, "Control character in artifact name"});
        }
    }

    if (name.find("${") != name.npos)
    {
        return Result<void>::failure({ErrorCode::InvalidInput, "Unresolved interpolation in artifact name"});
    }

    return Result<void>::success();
}

Result<std::string> zip_filename(std::string_view stem)
{
    auto valid = validate_logical_name(stem);
    if (auto *error = valid.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    return Result<std::string>::success(std::string(stem) + ".zip");
}

Result<std::string> identity_json(const build::Identity &identity)
{
    auto role = build::role_name(identity.role);
    if (auto *error = role.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto configuration = build::configuration_name(identity.configuration);
    if (auto *error = configuration.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto platform = build::platform_name(identity.platform);
    if (auto *error = platform.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto architecture = build::architecture_name(identity.architecture);
    if (auto *error = architecture.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto result = "{\"engine\":" + json_string(identity.engine) +
                  ",\"role\":" + json_string(*role.value_if()) +
                  ",\"configuration\":" + json_string(*configuration.value_if()) +
                  ",\"platform\":" + json_string(*platform.value_if()) +
                  ",\"architecture\":" + json_string(*architecture.value_if());
    if (identity.target)
    {
        result += ",\"target\":" + json_string(*identity.target);
    }

    if (identity.engine_build)
    {
        result += ",\"engine_build\":" + json_string(*identity.engine_build);
    }

    return Result<std::string>::success(result + '}');
}

std::string content_qualification_json(const ContentQualification &qualification)
{
    return "{\"report_sha256\":" + json_string(qualification.report_sha256) +
           ",\"warnings\":" + std::to_string(qualification.warnings) +
           ",\"explained_unexpected\":" + std::to_string(qualification.explained_unexpected) + '}';
}

} // namespace dh::artifacts
