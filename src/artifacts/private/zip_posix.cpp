#include "manifest_encoding.hpp"
#include <artifacts/verified_archive.hpp>

namespace fs = std::filesystem;

namespace dh::artifacts
{
Result<void> verify_archive_stage(const VerifiedProduct &, const std::function<Result<void>()> &)
{
    return Result<void>::success();
}

Result<FileEvidence> verify_zip(const fs::path &, const FileInventory &,
                                const std::function<Result<void>()> &)
{
    return Result<FileEvidence>::failure({ErrorCode::Unavailable, "Verified ZIP export requires Windows"});
}

Result<ZipExport> verify_zip_export(const fs::path &, const Manifest &, const FileEvidence &,
                                    const std::function<Result<void>()> &)
{
    return Result<ZipExport>::failure({ErrorCode::Unavailable, "Verified ZIP reuse requires Windows"});
}

Result<ZipExport> export_zip(const VerifiedProduct &, const fs::path &, const std::function<Result<void>()> &)
{
    return Result<ZipExport>::failure({ErrorCode::Unavailable, "Verified ZIP export requires Windows"});
}
} // namespace dh::artifacts
