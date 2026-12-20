#include "darkhephy/perforce/perforce_source.hpp"

namespace dh::source_control
{
Snapshot inspect_perforce_project(const std::filesystem::path &)
{
    return {.diagnostic = "Perforce source inspection requires a Windows worker"};
}

std::optional<EngineImport> inspect_perforce_engine(const std::filesystem::path &, GitRevisionView)
{
    throw std::runtime_error("Perforce engine source inspection requires a Windows worker");
}

EditorSource inspect_ugs_source(const std::filesystem::path &, const std::filesystem::path &, GitRevisionView)
{
    throw std::runtime_error("UGS editor bundles require a Windows Perforce worker");
}

UgsApplicationSource materialize_ugs_application(const std::filesystem::path &, GitRevisionView,
                                                 const std::filesystem::path &, const std::function<void()> &)
{
    throw std::runtime_error("UGS application updates require Windows x64");
}

std::string publish_archive(std::string_view, const artifacts::ZipExport &, const artifacts::ArchiveVersion &,
                            const std::filesystem::path &, const std::function<void()> &)
{
    throw std::runtime_error("Perforce publication requires Windows x64");
}
} // namespace dh::source_control
