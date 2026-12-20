#pragma once

#include "darkhephy/artifacts/artifacts.hpp"
#include "darkhephy/platform_contracts/legacy/paths.hpp"
#include <atomic>
#include <chrono>
#include <fstream>
#include <stdexcept>

namespace fs = std::filesystem;
namespace artifact = dh::artifacts;

namespace dh::artifacts::testing
{
struct ProductFixture
{
    static VerifiedProduct verified(const Manifest &manifest, const std::filesystem::path &stage,
                                    bool legacy_schema1 = false, const std::filesystem::path &report = {})
    {
        return {manifest, stage, legacy_schema1, report};
    }
};
} // namespace dh::artifacts::testing

namespace tests
{
inline void write(const fs::path &path, std::string_view bytes)
{
    std::ofstream output(path, std::ios::binary);
    output << bytes;
    output.close();
    if (!output)
    {
        throw std::runtime_error("Cannot write test fixture");
    }
}

inline artifact::Manifest test_manifest(artifact::FileInventory files)
{
    using namespace dh::build;
    return {artifact::GamePackage{BuildRole::Game},
            {.project = "Harbor.uproject",
             .build = Identity{"unreal", BuildRole::Game, BuildConfiguration::Development,
                               TargetPlatform::Windows, Architecture::X64, "Harbor", "fixture-engine-build"}},
            std::move(files),
            artifact::StrictGameQualification{{"/Game/Maps/Harbor"}, {}}};
}

struct Fixture
{
    fs::path root;
    fs::path stage;
    fs::path store;

    struct StagedFixture
    {
        artifact::Manifest manifest;
        fs::path stage;
        bool legacy_schema1 = false;
        fs::path report{};
    };

    StagedFixture product;

    Fixture()
    {
        static std::atomic<unsigned> next;
        root =
            fs::temp_directory_path() /
            ("dh-artifacts-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
             "-" + std::to_string(++next));
        stage = root / "stage";
        store = root / "store";
        fs::create_directories(stage / "game");
        const auto file = stage / "game/artifact.pak";
        write(file, "abc");
        product = {test_manifest({{"game/artifact.pak", artifact::measure(file)}}), stage};
    }

    ~Fixture()
    {
        std::error_code ignored;
        fs::remove_all(root, ignored);
    }
};

fs::path environment_path(const wchar_t *name);

inline artifact::Receipt publish_directory(const fs::path &destination, std::string store,
                                           const Fixture::StagedFixture &fixture,
                                           const std::function<void()> &checkpoint = {})
{
    artifact::DirectoryProvider provider(destination);
    const artifact::PublicationRequest request{std::move(store), fixture.manifest.product,
                                               fixture.manifest.origin.build.value(),
                                               fixture.manifest.logical_name};
    const auto product = artifact::testing::ProductFixture::verified(fixture.manifest, fixture.stage,
                                                                     fixture.legacy_schema1, fixture.report);
    return artifact::publish_verified(provider, request, product, checkpoint);
}

inline fs::path drop_directory(const artifact::Receipt &receipt)
{
    return dh::from_utf8(receipt.location.reference).parent_path().make_preferred();
}

class RecordingProvider final : public artifact::PublicationProvider
{
  public:
    size_t calls = 0;
    std::optional<std::string> name;

  private:
    artifact::PublicationLocation commit(const artifact::PublicationRequest &request,
                                         const artifact::VerifiedProduct &,
                                         const std::function<void()> &) override
    {
        ++calls;
        name = request.logical_name;
        return {"test-key", "test-reference"};
    }
};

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
