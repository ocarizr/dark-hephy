#pragma once

#include <directory/provider.hpp>
#include <result/throwing_boundary.hpp>
#include <test_support/artifacts_test/archive_fixture.hpp>

namespace tests
{
inline artifact::Receipt publish_directory(const fs::path &destination, std::string store,
                                           const Fixture::StagedFixture &fixture,
                                           const std::function<dh::Result<void>()> &checkpoint = {})
{
    artifact::DirectoryProvider provider(destination);
    const artifact::PublicationRequest request{std::move(store), fixture.manifest.product,
                                               fixture.manifest.origin.build.value(),
                                               fixture.manifest.logical_name};
    const auto product = artifact::testing::ProductFixture::verified(fixture.manifest, fixture.stage,
                                                                     fixture.legacy_schema1, fixture.report);
    return dh::legacy::value_or_throw(artifact::publish_verified(provider, request, product, checkpoint));
}

inline fs::path drop_directory(const artifact::Receipt &receipt)
{
    return dh::from_utf8(receipt.location.reference).parent_path().make_preferred();
}

inline size_t complete_drops(const fs::path &store)
{
    size_t drops = 0;
    for (const auto &entry : fs::directory_iterator(store))
    {
        if (fs::is_regular_file(entry.path() / artifact::receipt_filename))
        {
            ++drops;
        }
    }

    return drops;
}
} // namespace tests
