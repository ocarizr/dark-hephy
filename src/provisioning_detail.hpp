#pragma once
#include "provisioning.hpp"

namespace dh::provisioning::detail
{
inline constexpr auto receipt_filename = ".darkhephy-preparation-v1";

Action resolve(const environment::RequirementId &id, environment::Version version,
               const std::filesystem::path &root, const Grants &grants, std::stop_token stop = {});
bool exists(const std::filesystem::path &path);

#ifdef _WIN32
void check_cancellation(std::stop_token stop);
std::string inventory(const std::filesystem::path &directory, bool installed, std::stop_token stop = {},
                      bool flush = false);
void scan_archive(const std::filesystem::path &archive, const std::filesystem::path &destination = {},
                  std::stop_token stop = {});
void run_installer(const std::filesystem::path &file, const std::filesystem::path &io,
                   const std::filesystem::path &installation, std::stop_token stop);
#endif
} // namespace dh::provisioning::detail
