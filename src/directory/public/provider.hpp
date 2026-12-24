#pragma once

#include <artifacts/publication_provider.hpp>
#include <artifacts/verified_archive.hpp>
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
    Result<PublicationLocation> commit(const PublicationRequest &request, const VerifiedProduct &product,
                                       const std::function<dh::Result<void>()> &checkpoint) override;

    Result<PublicationLocation> commit_archive(const PublicationRequest &request,
                                               const VerifiedProduct &product,
                                               const std::function<dh::Result<void>()> &checkpoint);
    std::filesystem::path destination;
    const ZipExport *archive;
};

} // namespace dh::artifacts
