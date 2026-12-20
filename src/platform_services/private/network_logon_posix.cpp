#include <darkhephy/platform_contracts/network_logon.hpp>
#include <stdexcept>

namespace dh::platform
{
std::unique_ptr<NetworkLogon> start_network_logon(std::span<const wchar_t>)
{
    throw std::invalid_argument("Explicit SMB credentials require Windows");
}

bool fixed_local_path(const std::filesystem::path &)
{
    return false;
}

void clear_credential(std::span<wchar_t> credential) noexcept
{
    volatile wchar_t *value = credential.data();
    for (size_t index = 0; index < credential.size(); ++index)
    {
        value[index] = L'\0';
    }
}
} // namespace dh::platform
