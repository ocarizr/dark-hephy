#include <directory/provider.hpp>

namespace dh::artifacts
{
Result<PublicationLocation> DirectoryProvider::commit(const PublicationRequest &, const VerifiedProduct &,
                                                      const std::function<Result<void>()> &)
{
    (void)destination;
    return Result<PublicationLocation>::failure(
        {ErrorCode::Unavailable, "Verified directory publication is unavailable on this host"});
}
} // namespace dh::artifacts
