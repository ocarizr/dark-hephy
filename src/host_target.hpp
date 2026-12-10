#pragma once

namespace dh
{
enum class HostTarget
{
    Windows,
    Linux,
    MacOS,
};

constexpr HostTarget current_host_target()
{
#if defined(_WIN32)
    return HostTarget::Windows;
#elif defined(__APPLE__)
    return HostTarget::MacOS;
#else
    return HostTarget::Linux;
#endif
}
} // namespace dh
