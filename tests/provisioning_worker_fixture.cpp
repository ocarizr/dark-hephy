#include "../src/artifacts.hpp"
#include "../src/provisioning.hpp"

int wmain(int argc, wchar_t **argv)
{
    namespace dhp = dh::provisioning;
    namespace fs = std::filesystem;
    if (argc != 4 || std::wstring_view(argv[1]) != L"--prepare-worker")
    {
        return 1;
    }

    const dh::environment::RequirementId sdk{dh::environment::RequirementKind::sdk, "fixture"};
    constexpr dh::environment::Version version{3, 2};
    const fs::path root(argv[2]);
    const fs::path payload(argv[3]);
    const dhp::Grants grants{
        {sdk, {version, dhp::UnattendedInstaller{payload, dh::artifacts::measure(payload).sha256}}}};
    const auto action = dhp::preview(sdk, dh::environment::VersionConstraint::exact(version), root, grants);
    if (const auto *prepared = std::get_if<dhp::Action>(&action))
    {
        dhp::prepare(*prepared, root, grants);
        return 0;
    }

    return 2;
}
