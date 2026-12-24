#include "adapter_internals.hpp"
#include <platform_contracts/legacy/paths.hpp>
#include <platform_contracts/process.hpp>
#include <result/throwing_boundary.hpp>

namespace fs = std::filesystem;

namespace dh::unreal_detail
{
int launch(const fs::path &exe, const std::vector<std::string> &args, const UnrealProcessContext &context,
           const fs::path &log, unsigned timeout_ms, const fs::path &working_directory,
           std::string_view windows_command_tail, ProcessOutput output, std::span<std::byte> private_response,
           bool allow_empty_response, const fs::path &private_input)
{
    auto result = platform::run_process({exe, args, context, log, working_directory,
                                         std::chrono::milliseconds(timeout_ms), windows_command_tail, output,
                                         private_response, allow_empty_response, private_input});
    if (const auto *error = result.error_if();
        error && (error->code == ErrorCode::Unavailable || error->code == ErrorCode::IoFailure))
    {
        return 1;
    }

    return dh::legacy::value_or_throw(std::move(result));
}

std::string utf8(const fs::path &path)
{
    return dh::path_utf8(path);
}

} // namespace dh::unreal_detail
