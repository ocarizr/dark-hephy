#include "setup_internals.hpp"
#include <artifacts/publication_compatibility.hpp>
#include <platform_contracts/effects.hpp>
#include <platform_contracts/paths.hpp>
#include <result/throwing_boundary.hpp>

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

    auto evidence_result = verified_file(*source.value_if(), stop);
    if (auto *error = evidence_result.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    const auto &evidence = *evidence_result.value_if();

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

dh::Error staging_error(std::string_view operation, const fs::path &path, const std::error_code &status)
{
    std::string reason(operation);
    auto name = platform::path_to_utf8(path);
    if (const auto *text = name.value_if())
    {
        reason += ": " + *text;
    }

    if (status)
    {
        reason += ": " + status.message();
    }

    return {ErrorCode::IoFailure, std::move(reason)};
}

Result<void> check_cancellation(const Cancellation &stop)
{
    if (!stop)
    {
        return Result<void>::success();
    }

    // The cancellation source belongs to the caller.
    try
    {
        if (stop())
        {
            return Result<void>::failure({ErrorCode::Cancelled, cancellation_reason});
        }
    }
    catch (const std::runtime_error &error)
    {
        return Result<void>::failure({ErrorCode::Unavailable, error.what()});
    }
    catch (const std::logic_error &error)
    {
        return Result<void>::failure({ErrorCode::InvalidState, error.what()});
    }

    return Result<void>::success();
}

Result<artifacts::FileEvidence> verified_file(const fs::path &source, const Cancellation &stop,
                                              const fs::path &destination)
{
    bool cancelled = false;
    const auto checkpoint = [&] {
        auto status = check_cancellation(stop);
        cancelled = !status;
        // CPP-11 Artifacts owns this legacy callback. It must stop synchronous I/O immediately.
        dh::legacy::value_or_throw(std::move(status));
    };
    try
    {
        return Result<artifacts::FileEvidence>::success(
            destination.empty() ? artifacts::measure(source, checkpoint)
                                : artifacts::copy_verified_file(source, destination, checkpoint));
    }
    catch (const std::runtime_error &error)
    {
        return Result<artifacts::FileEvidence>::failure(
            {cancelled ? ErrorCode::Cancelled : ErrorCode::Unavailable, error.what()});
    }
    catch (const std::invalid_argument &error)
    {
        return Result<artifacts::FileEvidence>::failure({ErrorCode::Unavailable, error.what()});
    }
}

Result<std::string> inventory_digest(std::string_view tree)
{
    try
    {
        return Result<std::string>::success(artifacts::sha256(tree));
    }
    catch (const std::runtime_error &error)
    {
        return Result<std::string>::failure({ErrorCode::Unavailable, error.what()});
    }
}

Result<void> validate_payload_component(const fs::path &component)
{
    auto name_result = platform::path_to_utf8(component);
    if (auto *error = name_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &name = *name_result.value_if();

    try
    {
        artifacts::validate_path_component(name);
        return Result<void>::success();
    }
    catch (const std::invalid_argument &error)
    {
        return Result<void>::failure({ErrorCode::Unavailable, error.what()});
    }
}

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

    auto tree_result = inventory(source, false, stop);
    if (auto *error = tree_result.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    const auto &tree = *tree_result.value_if();

    return inventory_digest(tree);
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
