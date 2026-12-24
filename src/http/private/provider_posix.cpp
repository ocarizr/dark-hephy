#include <http/provider.hpp>

namespace dh::artifacts
{
Result<PublicationLocation> HttpProvider::commit(const PublicationRequest &, const VerifiedProduct &,
                                                 const std::function<Result<void>()> &)
{
    (void)archive;
    (void)allow_loopback_fixture;
    return Result<PublicationLocation>::failure(
        {ErrorCode::Unavailable, "HTTP artifact publication requires Windows"});
}
} // namespace dh::artifacts
