#include "provisioning_detail.hpp"
#include <darkhephy/artifacts/artifacts.hpp>
#include <darkhephy/platform_contracts/effects.hpp>
#include <darkhephy/platform_contracts/legacy/paths.hpp>

namespace dh::provisioning::detail
{
namespace fs = std::filesystem;

namespace
{
fs::path verify_payload(const fs::path &file, std::string_view digest, const fs::path &root,
                        const Cancellation &stop)
{
    auto source = payload_file(file);
    const auto evidence = artifacts::measure(source, [&] { check_cancellation(stop); });
    if (evidence.sha256 != digest)
    {
        throw Error(Failure::Integrity,
                    "Payload SHA-256 does not match the operator pin: " + path_utf8(source));
    }

    if (artifacts::contains_path(root, source))
    {
        throw Error(Failure::Unavailable, "Keep operator payload files outside the dependency root");
    }

    return source;
}
} // namespace

std::string staged_source_identity(const fs::path &source, const Cancellation &stop)
{
    return detail::exists(source) ? artifacts::sha256(inventory(source, false, stop)) : std::string{};
}

Action inspect_managed_payload(const environment::RequirementId &id, environment::Version version,
                               const ManagedArchive &payload, const fs::path &root,
                               const fs::path &destination, const Cancellation &stop)
{
    auto source = verify_payload(payload.file, payload.sha256, root, stop);
    scan_archive(source, {}, stop);
    return {id, version, std::move(source), destination, Provider::ManagedArchive, payload.sha256};
}

Action inspect_managed_payload(const environment::RequirementId &id, environment::Version version,
                               const UnattendedInstaller &payload, const fs::path &root,
                               const fs::path &destination, const Cancellation &stop)
{
    auto source = verify_payload(payload.file, payload.sha256, root, stop);
    if (source.extension() != L".exe" ||
        platform::windows_executable(source) != platform::WindowsExecutable::X64)
    {
        throw Error(Failure::Unavailable, "Use a native Windows x64 .exe installer: " + path_utf8(source));
    }

    return {id, version, std::move(source), destination, Provider::UnattendedInstaller, payload.sha256};
}
} // namespace dh::provisioning::detail
