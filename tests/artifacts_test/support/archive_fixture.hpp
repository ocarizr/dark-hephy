#pragma once

#include <CppUnitTest.h>
#include <artifacts/publication_compatibility.hpp>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <platform_contracts/legacy/paths.hpp>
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
        auto measured = artifact::measure(file);
        if (const auto *error = measured.error_if())
        {
            const std::wstring message(error->message.begin(), error->message.end());
            Microsoft::VisualStudio::CppUnitTestFramework::Assert::Fail(message.c_str());
        }

        product = {test_manifest({{"game/artifact.pak", std::move(*measured.value_if())}}), stage};
    }

    ~Fixture()
    {
        std::error_code ignored;
        fs::remove_all(root, ignored);
    }
};

inline fs::path environment_path(const wchar_t *name)
{
    const auto *value = _wgetenv(name);
    return value ? fs::path(value) : fs::path{};
}

class RecordingProvider final : public artifact::PublicationProvider
{
  public:
    size_t calls = 0;
    std::optional<std::string> name;

  private:
    dh::Result<artifact::PublicationLocation> commit(const artifact::PublicationRequest &request,
                                                     const artifact::VerifiedProduct &,
                                                     const std::function<dh::Result<void>()> &) override
    {
        ++calls;
        name = request.logical_name;
        return dh::Result<artifact::PublicationLocation>::success(
            artifact::PublicationLocation{"test-key", "test-reference"});
    }
};

} // namespace tests
