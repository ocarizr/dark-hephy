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
    std::unique_ptr<artifacts::PublicationProvider> (*directory)(std::filesystem::path,
                                                                 const artifacts::ZipExport *);
    std::unique_ptr<artifacts::PublicationProvider> (*http)(artifacts::HttpPublication,
                                                            const artifacts::ZipExport &,
                                                            artifacts::PublicationBearer);
};

application::Commands commands(std::span<const EngineAdapter> engines, Providers providers);
} // namespace dh::production
