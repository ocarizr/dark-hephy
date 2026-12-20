#include "windows_handle.hpp"
#include <algorithm>
#include <darkhephy/platform_contracts/network_logon.hpp>
#include <stdexcept>

namespace dh::platform
{
namespace
{
class SmbLogon final : public NetworkLogon
{
  public:
    explicit SmbLogon(std::span<const wchar_t> credential)
    {
        const auto field = [&] {
            const auto end = std::ranges::find(credential, L'\0');
            if (end == credential.end())
            {
                throw std::runtime_error("Invalid SMB credential response");
            }

            const auto *text = credential.data();
            credential = credential.subspan(static_cast<size_t>(end - credential.begin()) + 1);
            return text;
        };

        const auto *username = field();
        const auto *domain = field();
        const auto *password = field();
        if (!*username || !*password ||
            !LogonUserW(username, *domain ? domain : nullptr, password, LOGON32_LOGON_NEW_CREDENTIALS,
                        LOGON32_PROVIDER_WINNT50, &token))
        {
            throw std::runtime_error("Could not establish the isolated SMB network logon");
        }

        if (!ImpersonateLoggedOnUser(token))
        {
            CloseHandle(token);
            throw std::runtime_error("Could not activate the isolated SMB network logon");
        }
    }

    ~SmbLogon() override
    {
        if (!RevertToSelf())
        {
            std::terminate();
        }

        CloseHandle(token);
    }

    SmbLogon(const SmbLogon &) = delete;
    SmbLogon &operator=(const SmbLogon &) = delete;

  private:
    HANDLE token = nullptr;
};

} // namespace

std::unique_ptr<NetworkLogon> start_network_logon(std::span<const wchar_t> credential)
{
    return std::make_unique<SmbLogon>(credential);
}

bool fixed_local_path(const std::filesystem::path &path)
{
    return GetDriveTypeW(path.root_path().c_str()) == DRIVE_FIXED;
}

void clear_credential(std::span<wchar_t> credential) noexcept
{
    SecureZeroMemory(credential.data(), credential.size_bytes());
}
} // namespace dh::platform
