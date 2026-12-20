#pragma once

#include "darkhephy/application/application_commands.hpp"
#include "darkhephy/artifacts/artifacts.hpp"
#include "darkhephy/artifacts/contracts/http_publication.hpp"
#include "darkhephy/unreal/unreal.hpp"
#include <darkhephy/ugs/distribution.hpp>
#include <memory>

namespace dh::production
{
struct Providers
{
    UnrealOperationPorts (*unreal)(UnrealTools);
    source_control::InspectProject project_source;
    source_control::InspectEngine engine_source;
    ugs::EditorPorts editor_distribution;
    ugs::ApplicationPorts ugs_application;
    void (*validate_ugs_archive)(std::string_view, const std::filesystem::path &);
    ugs::PublishArchive publish_ugs_archive;
    std::unique_ptr<artifacts::PublicationProvider> (*directory)(std::filesystem::path,
                                                                 const artifacts::ZipExport *);
    std::unique_ptr<artifacts::PublicationProvider> (*http)(artifacts::HttpPublication,
                                                            const artifacts::ZipExport &,
                                                            artifacts::PublicationBearer);
};

void wire_ugs_engine(ugs::EditorPorts &editor, ugs::ApplicationPorts &update);

application::Commands commands(std::span<const EngineAdapter> engines, Providers providers);
} // namespace dh::production
