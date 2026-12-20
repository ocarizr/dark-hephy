#pragma once

#include "darkhephy/application/application_commands.hpp"
#include "darkhephy/artifacts/artifacts.hpp"
#include "darkhephy/artifacts/contracts/http_publication.hpp"
#include "darkhephy/unreal/unreal.hpp"
#include <memory>

namespace dh::production
{
struct Providers
{
    UnrealOperationPorts (*unreal)(UnrealTools);
    source_control::InspectProject project_source;
    source_control::InspectEngine engine_source;
    source_control::InspectEditor editor_source;
    source_control::MaterializeUgsApplication ugs_application;
    void (*validate_ugs_archive)(std::string_view, const std::filesystem::path &);
    std::string (*publish_ugs_archive)(std::string_view, const artifacts::ZipExport &,
                                       const artifacts::ArchiveVersion &, const std::filesystem::path &,
                                       const std::function<void()> &);
    std::unique_ptr<artifacts::PublicationProvider> (*directory)(std::filesystem::path,
                                                                 const artifacts::ZipExport *);
    std::unique_ptr<artifacts::PublicationProvider> (*http)(artifacts::HttpPublication,
                                                            const artifacts::ZipExport &,
                                                            artifacts::PublicationBearer);
};

application::Commands commands(std::span<const EngineAdapter> engines, Providers providers);
} // namespace dh::production
