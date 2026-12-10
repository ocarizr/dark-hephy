#include "artifacts.hpp"
#include "dependency_inspection.hpp"
#include "paths.hpp"
#include "provisioning_detail.hpp"
#include <algorithm>
#include <iterator>
#include <type_traits>
#ifdef _WIN32
#include <windows.h>
#endif

namespace dh::provisioning
{
namespace fs = std::filesystem;

namespace
{
bool supported(const environment::RequirementId &id)
{
    constexpr std::string_view name_characters = "abcdefghijklmnopqrstuvwxyz0123456789_";
    return (id.kind == environment::RequirementKind::tool || id.kind == environment::RequirementKind::sdk) &&
           !id.name.empty() && id.name.front() >= 'a' && id.name.front() <= 'z' &&
           id.name.find_first_not_of(name_characters) == std::string::npos;
}

fs::path resolve_path(const fs::path &root, const fs::path &relative)
{
    if (!root.is_absolute() || root != root.lexically_normal())
    {
        throw Error(Failure::Unavailable, "Use an existing absolute, normalized operator directory");
    }

    const auto generic = relative.generic_u8string();
    return artifacts::resolve_destination(root, root, std::string(generic.begin(), generic.end()));
}

#ifdef _WIN32
void require_local_ntfs(const fs::path &root)
{
    const auto drive = root.root_path();
    wchar_t format[16]{};
    if (GetDriveTypeW(drive.c_str()) != DRIVE_FIXED ||
        !GetVolumeInformationW(drive.c_str(), nullptr, 0, nullptr, nullptr, nullptr, format,
                               static_cast<DWORD>(std::size(format))) ||
        std::wstring_view(format) != L"NTFS")
    {
        throw Error(Failure::Unavailable, "Use a local fixed NTFS dependency root");
    }
}

fs::path payload_file(const fs::path &file)
{
    artifacts::validate_path_component(path_utf8(file.filename()));
    const auto root = file.parent_path();
    const auto parent = resolve_path(root, root);
    return parent / file.filename();
}
#endif
} // namespace

bool detail::exists(const fs::path &path)
{
    return fs::exists(fs::symlink_status(path));
}

Action detail::resolve(const environment::RequirementId &id, environment::Version version,
                       const fs::path &root, const Grants &grants, [[maybe_unused]] const Cancellation &stop)
{
    if (!supported(id))
    {
        throw Error(Failure::Unavailable, "No supported preparation for this requirement");
    }

    const auto grant = grants.find(id);
    if (grant == grants.end() || grant->second.version != version)
    {
        throw Error(Failure::Denied, "The operator profile does not authorize this preparation");
    }

    const auto relative = dependency_installation({}, id);
    auto destination = resolve_path(root, relative);
#ifdef _WIN32
    require_local_ntfs(destination);
#endif

    return std::visit(
        [&](const auto &payload) -> Action {
            using Source = std::decay_t<decltype(payload)>;
            if constexpr (std::is_same_v<Source, StagedDirectory>)
            {
                if (!payload.source_root.is_absolute())
                {
                    throw Error(Failure::Unavailable, "The staged dependency sourceRoot must be absolute");
                }

                auto source = resolve_path(payload.source_root, relative);
                if (artifacts::contains_path(source, destination) ||
                    artifacts::contains_path(destination, source))
                {
                    throw Error(Failure::Unavailable, "The staged dependency and destination overlap");
                }

                std::string identity;
#ifdef _WIN32
                if (detail::exists(source))
                {
                    identity = artifacts::sha256(inventory(source, false, stop));
                }
#endif
                const auto observed = observe_custom_installation(source, id.kind);
                if (observed.state != environment::ObservationState::present || observed.version != version)
                {
                    auto reason = "A matching staged dependency is unavailable. " + observed.detail;
                    if (observed.version)
                    {
                        reason += " (staged version " + environment::version_text(*observed.version) + ")";
                    }

                    throw Error(Failure::Unavailable, std::move(reason));
                }

                return {id,
                        version,
                        std::move(source),
                        destination,
                        Provider::StagedDirectory,
                        std::move(identity)};
            }
            else
            {
#ifdef _WIN32
                auto source = payload_file(payload.file);
                const auto evidence = artifacts::measure(source, [&] { check_cancellation(stop); });
                if (evidence.sha256 != payload.sha256)
                {
                    throw Error(Failure::Integrity,
                                "Payload SHA-256 does not match the operator pin: " + path_utf8(source));
                }

                if (artifacts::contains_path(root, source))
                {
                    throw Error(Failure::Unavailable,
                                "Keep operator payload files outside the dependency root");
                }

                if constexpr (std::is_same_v<Source, ManagedArchive>)
                {
                    scan_archive(source, {}, stop);
                    return {id,
                            version,
                            std::move(source),
                            destination,
                            Provider::ManagedArchive,
                            payload.sha256};
                }
                else
                {
                    if (source.extension() != L".exe" || windows_executable(source) != WindowsExecutable::X64)
                    {
                        throw Error(Failure::Unavailable,
                                    "Use a native Windows x64 .exe installer: " + path_utf8(source));
                    }

                    return {id,
                            version,
                            std::move(source),
                            destination,
                            Provider::UnattendedInstaller,
                            payload.sha256};
                }
#else
                throw Error(Failure::Unavailable,
                            "Managed archive and installer preparation require Windows x64");
#endif
            }
        },
        grant->second.payload);
}

Preview preview(const environment::RequirementId &id, const environment::VersionConstraint &required,
                const fs::path &root, const Grants &grants)
{
    const auto version = required.minimum();
    if (!version || required.maximum() != version)
    {
        return Unavailable{Failure::Unavailable, "No supported preparation for this requirement"};
    }

    try
    {
        auto action = detail::resolve(id, *version, root, grants);
        if (detail::exists(action.destination))
        {
            return Unavailable{Failure::Conflict, "The dependency destination already exists"};
        }

        return action;
    }
    catch (const Error &error)
    {
        return Unavailable{error.failure, error.what()};
    }
    catch (const std::exception &error)
    {
        return Unavailable{Failure::Unavailable, error.what()};
    }
}

#ifndef _WIN32
Outcome prepare(const Action &, const fs::path &, const Grants &, const Cancellation &)
{
    throw Error(Failure::Unavailable, "Preparing dependencies requires Windows x64");
}
#endif
} // namespace dh::provisioning
