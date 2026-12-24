#include "distribution_detail.hpp"
#include <artifacts/publication_compatibility.hpp>

namespace dh::ugs
{
Result<fs::path> publish_archive(std::string_view destination, const artifacts::ZipExport &archive,
                                 const artifacts::ArchiveVersion &version, const fs::path &output,
                                 const Checkpoint &checkpoint, PublishArchive publish)
{
    if (!publish)
    {
        return Result<fs::path>::failure({ErrorCode::Unavailable, "UGS archive publication is unavailable"});
    }

    if (checkpoint)
    {
        auto ready = checkpoint();
        if (auto *error = ready.error_if())
        {
            return Result<fs::path>::failure(std::move(*error));
        }
    }

    auto receipt = publish(destination, archive, version, output, checkpoint);
    if (auto *error = receipt.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    const auto pending = output / "receipt.pending";
    auto committed = output / artifacts::receipt_filename;
    auto recorded = detail::write_text(pending, *receipt.value_if());
    if (auto *error = recorded.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    std::error_code status;
    fs::rename(pending, committed, status);
    if (status)
    {
        return Result<fs::path>::failure(
            {ErrorCode::IoFailure, "Cannot commit UGS publication receipt: " + status.message()});
    }

    return Result<fs::path>::success(std::move(committed));
}
} // namespace dh::ugs
