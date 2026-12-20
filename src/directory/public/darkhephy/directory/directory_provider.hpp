#pragma once

#include "darkhephy/artifacts/publication_provider.hpp"
#include "darkhephy/artifacts/verified_archive.hpp"
#include <utility>

namespace dh::artifacts
{
class DirectoryProvider final : public PublicationProvider
{
  public:
    explicit DirectoryProvider(std::filesystem::path destination, const ZipExport *archive = nullptr)
        : destination(std::move(destination)), archive(archive)
    {
    }

  private:
    PublicationLocation commit(const PublicationRequest &request, const VerifiedProduct &product,
                               const std::function<void()> &checkpoint) override;

    PublicationLocation commit_archive(const PublicationRequest &request, const VerifiedProduct &product,
                                       const std::function<void()> &checkpoint);
    std::filesystem::path destination;
    const ZipExport *archive;
};

} // namespace dh::artifacts
