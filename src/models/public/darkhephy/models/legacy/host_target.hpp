#pragma once
#include <darkhephy/models/host_target.hpp>

namespace dh
{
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
