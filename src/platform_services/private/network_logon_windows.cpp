#include "windows_handle.hpp"
#include <algorithm>
#include <exception>
#include <platform_contracts/network_logon.hpp>

namespace dh::platform
{
namespace
{
class SmbLogon final : public NetworkLogon
{
  public:
    explicit SmbLogon(windows::Handle token) : token_(std::move(token))
    {
    }

    Result<void> activate()
    {
        if (!ImpersonateLoggedOnUser(token_.get()))
        {
            const auto status = GetLastError();
            return Result<void>::failure(
                {ErrorCode::DependencyFailure,
                 "Could not activate the isolated SMB network logon (Windows error " +
                     std::to_string(status) + ")"});
        }

        active_ = true;
        return Result<void>::success();
    }

    ~SmbLogon() override
    {
        if (active_ && !RevertToSelf())
        {
            std::terminate();
        }
    }

    SmbLogon(const SmbLogon &) = delete;
    SmbLogon &operator=(const SmbLogon &) = delete;

  private:
    windows::Handle token_;
    bool active_ = false;
};

const wchar_t *credential_field(std::span<const wchar_t> &credential)
{
    const auto end = std::ranges::find(credential, L'\0');
    if (end == credential.end())
    {
        return nullptr;
    }

    const auto *text = credential.data();
    credential = credential.subspan(static_cast<size_t>(end - credential.begin()) + 1);
    return text;
}
} // namespace

Result<std::unique_ptr<NetworkLogon>> start_network_logon(std::span<const wchar_t> credential)
{
    const auto *username = credential_field(credential);
    const auto *domain = credential_field(credential);
    const auto *password = credential_field(credential);
    if (!username || !domain || !password)
    {
        return Result<std::unique_ptr<NetworkLogon>>::failure(
            {ErrorCode::DependencyFailure, "Invalid SMB credential response"});
    }

    if (!*username || !*password)
    {
        return Result<std::unique_ptr<NetworkLogon>>::failure(
            {ErrorCode::DependencyFailure, "Could not establish the isolated SMB network logon"});
    }

    HANDLE token{};
    if (!LogonUserW(username, *domain ? domain : nullptr, password, LOGON32_LOGON_NEW_CREDENTIALS,
                    LOGON32_PROVIDER_WINNT50, &token))
    {
        const auto status = GetLastError();
        return Result<std::unique_ptr<NetworkLogon>>::failure(
            {ErrorCode::DependencyFailure,
             "Could not establish the isolated SMB network logon (Windows error " + std::to_string(status) +
                 ")"});
    }

    auto owned = windows::own_handle(token);
    auto session = std::make_unique<SmbLogon>(std::move(owned));
    auto activated = session->activate();
    if (auto *error = activated.error_if())
    {
        return Result<std::unique_ptr<NetworkLogon>>::failure(std::move(*error));
    }

    return Result<std::unique_ptr<NetworkLogon>>::success(std::move(session));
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
