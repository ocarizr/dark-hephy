#pragma once
#include "provisioning.hpp"

namespace dh::provisioning::detail
{
inline constexpr auto receipt_filename = ".darkhephy-preparation-v1";
inline constexpr auto cancellation_reason = "Dependency preparation was cancelled";

Action resolve(const environment::RequirementId &id, environment::Version version,
               const std::filesystem::path &root, const Grants &grants, const Cancellation &stop = {});
bool exists(const std::filesystem::path &path);

#ifdef _WIN32
void check_cancellation(const Cancellation &stop);
std::string inventory(const std::filesystem::path &directory, bool installed, const Cancellation &stop = {},
                      bool flush = false);
void scan_archive(const std::filesystem::path &archive, const std::filesystem::path &destination = {},
                  const Cancellation &stop = {});
void run_installer(const std::filesystem::path &file, const std::filesystem::path &io,
                   const std::filesystem::path &installation, const Cancellation &stop);
#endif
} // namespace dh::provisioning::detail
