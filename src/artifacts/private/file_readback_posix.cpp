#include "manifest_encoding.hpp"
#include <artifacts/contracts/file_readback.hpp>

namespace dh::artifacts
{
Result<void> require_artifact_host(const char *message)
{
    return Result<void>::failure({ErrorCode::Unavailable, message});
}

Result<std::string> hash_artifact_text(std::string_view, const char *unavailable)
{
    return Result<std::string>::failure({ErrorCode::Unavailable, unavailable});
}

Result<std::string> sha256(std::string_view)
{
    return Result<std::string>::failure(
        {ErrorCode::Unavailable, "Artifact content hashing is unavailable on this host"});
}

Result<FileEvidence> measure(const std::filesystem::path &, const std::function<Result<void>()> &)
{
    return Result<FileEvidence>::failure(
        {ErrorCode::Unavailable, "Verified package evidence is unavailable on this host"});
}

Result<FileEvidence> copy_verified_file(const std::filesystem::path &, const std::filesystem::path &,
                                        const std::function<Result<void>()> &)
{
    return Result<FileEvidence>::failure(
        {ErrorCode::Unavailable, "Verified package evidence is unavailable on this host"});
}

} // namespace dh::artifacts
