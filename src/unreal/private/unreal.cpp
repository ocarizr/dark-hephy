#include "darkhephy/platform_contracts/legacy/paths.hpp"
#include "unreal_detail.hpp"

namespace fs = std::filesystem;

namespace dh::unreal_detail
{
int launch(const fs::path &exe, const std::vector<std::string> &args, const UnrealProcessContext &context,
           const fs::path &log, unsigned timeout_ms, const fs::path &working_directory,
           std::string_view windows_command_tail, ProcessOutput output, std::span<std::byte> private_response,
           bool allow_empty_response, const fs::path &private_input)
{
    return platform::run_process({exe, args, context, log, working_directory,
                                  std::chrono::milliseconds(timeout_ms), windows_command_tail, output,
                                  private_response, allow_empty_response, private_input});
}

std::string utf8(const fs::path &path)
{
    return dh::path_utf8(path);
}

} // namespace dh::unreal_detail

namespace dh
{
#ifndef _WIN32
EngineAdapter unreal_package_adapter(const fs::path &, HostTarget, source_control::InspectEngine)
{
    return unreal_adapter;
}

engine::CompletedOperation unreal_detail::package_selected(
    const UnrealTools &, HostTarget, const ResolvedBuild &, const ResolvedPackageOptions &, const fs::path &,
    const fs::path &, std::optional<artifacts::VerifiedProduct> *, const UnrealProcessContext &)
{
    throw std::invalid_argument("Unreal selected packaging requires a qualified installation and mode");
}

void validate_unreal_package_output(const fs::path &, const fs::path &)
{
}
#endif

} // namespace dh
