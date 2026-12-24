#include <perforce/source.hpp>

namespace dh::source_control
{
Snapshot inspect_perforce_project(const std::filesystem::path &)
{
    return {.diagnostic = "Perforce source inspection requires a Windows worker"};
}

Result<std::optional<EngineImport>> inspect_perforce_engine(const std::filesystem::path &, GitRevisionView)
{
    return Result<std::optional<EngineImport>>::failure(
        {ErrorCode::Unavailable, "Perforce engine source inspection requires a Windows worker"});
}

Result<EditorSource> inspect_ugs_source(const std::filesystem::path &, const std::filesystem::path &,
                                        GitRevisionView)
{
    return Result<EditorSource>::failure(
        {ErrorCode::Unavailable, "UGS editor bundles require a Windows Perforce worker"});
}

Result<UgsApplicationSource> materialize_ugs_application(const std::filesystem::path &, GitRevisionView,
                                                         const std::filesystem::path &,
                                                         const std::function<dh::Result<void>()> &)
{
    return Result<UgsApplicationSource>::failure(
        {ErrorCode::Unavailable, "UGS application updates require Windows x64"});
}

Result<std::string> publish_archive(std::string_view, const artifacts::ZipExport &,
                                    const artifacts::ArchiveVersion &, const std::filesystem::path &,
                                    const std::function<dh::Result<void>()> &)
{
    return Result<std::string>::failure(
        {ErrorCode::Unavailable, "Perforce publication requires Windows x64"});
}
} // namespace dh::source_control
