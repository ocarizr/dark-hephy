#include "distribution_detail.hpp"
#include <artifacts/publication_compatibility.hpp>

namespace dh::ugs
{
fs::path publish_archive(std::string_view destination, const artifacts::ZipExport &archive,
                         const artifacts::ArchiveVersion &version, const fs::path &output,
                         const Checkpoint &checkpoint, PublishArchive publish)
{
    const auto receipt = publish(destination, archive, version, output, checkpoint);
    const auto pending = output / "receipt.pending";
    const auto committed = output / artifacts::receipt_filename;
    detail::write_text(pending, receipt);
    fs::rename(pending, committed);
    return committed;
}
} // namespace dh::ugs
