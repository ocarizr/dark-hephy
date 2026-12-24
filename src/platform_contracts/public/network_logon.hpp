#pragma once

#include <filesystem>
#include <memory>
#include <result/result.hpp>
#include <span>

namespace dh::platform
{
class NetworkLogon
{
  public:
    virtual ~NetworkLogon() = default;
};

Result<std::unique_ptr<NetworkLogon>> start_network_logon(std::span<const wchar_t> credential);
bool fixed_local_path(const std::filesystem::path &path);
void clear_credential(std::span<wchar_t> credential) noexcept;
} // namespace dh::platform
