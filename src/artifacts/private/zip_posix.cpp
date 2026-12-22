#include "manifest_encoding.hpp"
#include <artifacts/publication_compatibility.hpp>
#include <stdexcept>

namespace fs = std::filesystem;

namespace dh::artifacts
{
void verify_archive_stage(const VerifiedProduct &product, const std::function<void()> &checkpoint)
{
    (void)product;
    (void)checkpoint;
}

FileEvidence verify_zip(const fs::path &path, const FileInventory &inventory,
                        const std::function<void()> &checkpoint)
{
    (void)path;
    (void)inventory;
    (void)checkpoint;
    throw std::runtime_error("Verified ZIP export requires Windows");
}

ZipExport verify_zip_export(const fs::path &path, const Manifest &manifest, const FileEvidence &expected,
                            const std::function<void()> &checkpoint)
{
    (void)path;
    (void)manifest;
    (void)expected;
    (void)checkpoint;
    throw std::runtime_error("Verified ZIP reuse requires Windows");
}

ZipExport export_zip(const VerifiedProduct &product, const fs::path &directory,
                     const std::function<void()> &checkpoint)
{
    (void)product;
    (void)directory;
    (void)checkpoint;
    throw std::runtime_error("Verified ZIP export requires Windows");
}
} // namespace dh::artifacts
