#include "setup_internals.hpp"
#include <artifacts/publication_compatibility.hpp>
#include <platform_contracts/effects.hpp>
#include <platform_contracts/paths.hpp>

namespace dh::provisioning::detail
{
namespace fs = std::filesystem;

namespace
{
Result<fs::path> verify_payload(const fs::path &file, std::string_view digest, const fs::path &root,
                                const Cancellation &stop)
{
    auto source = payload_file(file);
    if (!source)
    {
        return source;
    }

    artifacts::FileEvidence evidence;
    // CPP-11 Artifacts owns file measurement and the throwing cancellation callback.
    try
    {
        evidence = artifacts::measure(*source.value_if(), [&] { check_cancellation(stop); });
    }
    catch (const Error &error)
    {
        return Result<fs::path>::failure({error_code(error.failure), error.what()});
    }
    catch (const std::runtime_error &error)
    {
        return Result<fs::path>::failure({ErrorCode::Unavailable, error.what()});
    }
    catch (const std::invalid_argument &error)
    {
        return Result<fs::path>::failure({ErrorCode::Unavailable, error.what()});
    }

    if (evidence.sha256 != digest)
    {
        auto path = platform::path_to_utf8(*source.value_if());
        return Result<fs::path>::failure(
            {ErrorCode::DependencyFailure,
             path ? "Payload SHA-256 does not match the operator pin: " + *path.value_if()
                  : "Payload SHA-256 does not match the operator pin"});
    }

    if (artifacts::contains_path(root, *source.value_if()))
    {
        return Result<fs::path>::failure(
            {ErrorCode::Unavailable, "Keep operator payload files outside the dependency root"});
    }

    return source;
}
} // namespace

Result<std::string> staged_source_identity(const fs::path &source, const Cancellation &stop)
{
    std::error_code status;
    const auto entry = fs::symlink_status(source, status);
    if (status && status != std::errc::no_such_file_or_directory)
    {
        return Result<std::string>::failure(
            {ErrorCode::IoFailure, "Cannot inspect staged dependency: " + status.message()});
    }

    if (!fs::exists(entry))
    {
        return Result<std::string>::success();
    }

    try
    {
        return Result<std::string>::success(artifacts::sha256(inventory(source, false, stop)));
    }
    catch (const Error &error)
    {
        return Result<std::string>::failure({error_code(error.failure), error.what()});
    }
    catch (const std::runtime_error &error)
    {
        return Result<std::string>::failure({ErrorCode::Unavailable, error.what()});
    }
    catch (const std::invalid_argument &error)
    {
        return Result<std::string>::failure({ErrorCode::Unavailable, error.what()});
    }
}

Result<Action> inspect_managed_payload(const environment::RequirementId &id, environment::Version version,
                                       const ManagedArchive &payload, const fs::path &root,
                                       const fs::path &destination, const Cancellation &stop)
{
    auto source = verify_payload(payload.file, payload.sha256, root, stop);
    if (auto *error = source.error_if())
    {
        return Result<Action>::failure(std::move(*error));
    }

    auto scanned = scan_archive(*source.value_if(), {}, stop);
    if (auto *error = scanned.error_if())
    {
        return Result<Action>::failure(std::move(*error));
    }

    return Result<Action>::success(Action{id, version, std::move(*source.value_if()), destination,
                                          Provider::ManagedArchive, payload.sha256});
}

Result<Action> inspect_managed_payload(const environment::RequirementId &id, environment::Version version,
                                       const UnattendedInstaller &payload, const fs::path &root,
                                       const fs::path &destination, const Cancellation &stop)
{
    auto source = verify_payload(payload.file, payload.sha256, root, stop);
    if (auto *error = source.error_if())
    {
        return Result<Action>::failure(std::move(*error));
    }

    if (source.value_if()->extension() != L".exe" ||
        platform::windows_executable(*source.value_if()) != platform::WindowsExecutable::X64)
    {
        auto path = platform::path_to_utf8(*source.value_if());
        return Result<Action>::failure(
            {ErrorCode::Unavailable, path ? "Use a native Windows x64 .exe installer: " + *path.value_if()
                                          : "Use a native Windows x64 .exe installer"});
    }

    return Result<Action>::success(Action{id, version, std::move(*source.value_if()), destination,
                                          Provider::UnattendedInstaller, payload.sha256});
}
} // namespace dh::provisioning::detail
