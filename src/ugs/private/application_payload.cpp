#include "distribution_detail.hpp"
#include <algorithm>
#include <array>
#include <artifacts/publication_compatibility.hpp>
#include <fstream>
#include <platform_contracts/files.hpp>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/publication_paths.hpp>

namespace dh::ugs
{
using namespace detail;

namespace
{
std::string lower(std::string value)
{
    for (auto &letter : value)
    {
        if (letter >= 'A' && letter <= 'Z')
        {
            letter += 'a' - 'A';
        }
    }

    return value;
}

Result<void> check_path(const fs::path &root, const fs::path &path)
{
    std::error_code status;
    const auto canonical = fs::canonical(path, status);
    if (status || canonical != path || !artifacts::contains_path(root, path))
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, "UGS input escapes its root or crosses a linked directory"});
    }

    for (const auto &component : path.lexically_relative(root))
    {
        auto name = platform::path_to_utf8(component);
        if (auto *error = name.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto valid = artifacts::validate_path_component(*name.value_if());
        if (auto *error = valid.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    return Result<void>::success();
}

} // namespace

namespace
{
Result<bool> runtime_path(const fs::path &path)
{
    auto filename = platform::generic_path_to_utf8(path.filename());
    if (auto *error = filename.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    auto extension = platform::generic_path_to_utf8(path.extension());
    if (auto *error = extension.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto file = lower(std::move(*filename.value_if()));
    const auto ext = lower(std::move(*extension.value_if()));
    constexpr std::array forbidden{"cache", "caches", "obj", "source", ".git", ".vs", "secrets"};
    for (const auto &part : path)
    {
        auto name = platform::generic_path_to_utf8(part);
        if (auto *error = name.error_if())
        {
            return Result<bool>::failure(std::move(*error));
        }

        const auto key = lower(std::move(*name.value_if()));
        if (std::ranges::find(forbidden, key) != forbidden.end())
        {
            return Result<bool>::success(false);
        }
    }

    if (file == "toolbox.json")
    {
        return Result<bool>::success(true);
    }

    return Result<bool>::success(ext == ".exe" || ext == ".dll" || file.ends_with(".deps.json") ||
                                 file.ends_with(".runtimeconfig.json"));
}

Result<void> require_x64_application(const fs::path &path)
{
    std::ifstream file(path, std::ios::binary);
    std::array<unsigned char, 64> dos{};
    file.read(reinterpret_cast<char *>(dos.data()), dos.size());
    const auto offset = static_cast<unsigned>(dos[60]) | (static_cast<unsigned>(dos[61]) << 8) |
                        (static_cast<unsigned>(dos[62]) << 16) | (static_cast<unsigned>(dos[63]) << 24);
    if (!file || dos[0] != 'M' || dos[1] != 'Z' || offset < dos.size())
    {
        return Result<void>::failure(
            {ErrorCode::DependencyFailure, "UGS application has an invalid Windows executable header"});
    }

    std::array<unsigned char, 6> pe{};
    file.seekg(offset);
    file.read(reinterpret_cast<char *>(pe.data()), pe.size());
    if (!file || pe != std::array<unsigned char, 6>{'P', 'E', 0, 0, 0x64, 0x86})
    {
        return Result<void>::failure(
            {ErrorCode::DependencyFailure, "UGS application requires a Win64 executable"});
    }

    return Result<void>::success();
}

Result<void> require_informational_version(const fs::path &path, const std::string &version)
{
    auto bytes = platform::read_file(path, "Cannot read UGS assembly");
    if (auto *error = bytes.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }
    // The UTF-8 assembly attribute is emitted even when the Windows resource is localized.

    if (bytes.value_if()->find(version) == std::string::npos)
    {
        return Result<void>::failure({ErrorCode::DependencyFailure,
                                      "UGS assembly does not contain the expected informational version"});
    }

    return Result<void>::success();
}

Result<void> validate_application_runtime(const fs::path &published, const std::string &version)
{
    constexpr std::array required{"UnrealGameSync.exe",
                                  "UnrealGameSync.dll",
                                  "UnrealGameSync.deps.json",
                                  "UnrealGameSync.runtimeconfig.json",
                                  "ugs.exe",
                                  "ugs.dll",
                                  "ugs.deps.json",
                                  "ugs.runtimeconfig.json",
                                  "UnrealGameSyncShared.dll",
                                  "EpicGames.Perforce.dll",
                                  "System.Windows.Forms.dll",
                                  "coreclr.dll",
                                  "hostfxr.dll",
                                  "hostpolicy.dll",
                                  "Toolbox.json"};
    for (const auto *name_required : required)
    {
        const auto path = published / name_required;
        std::error_code status;
        if (!fs::is_regular_file(path, status) || fs::file_size(path, status) == 0 || status)
        {
            return Result<void>::failure(
                {ErrorCode::DependencyFailure,
                 "UGS publish is missing required runtime file " + std::string(name_required)});
        }
    }

    for (const auto *file : {"UnrealGameSync.exe", "ugs.exe"})
    {
        auto valid = require_x64_application(published / file);
        if (auto *error = valid.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    for (const auto *file : {"UnrealGameSync.dll", "ugs.dll"})
    {
        auto versioned = require_informational_version(published / file, version);
        if (auto *error = versioned.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    return Result<void>::success();
}

Result<void> collect_application_file(const fs::path &source, const fs::path &relative,
                                      const fs::path &destination, artifacts::FileInventory &files,
                                      const Checkpoint &checkpoint)
{
    std::error_code status;
    auto runtime = runtime_path(relative);
    if (auto *error = runtime.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*runtime.value_if())
    {
        auto filename = platform::generic_path_to_utf8(relative);
        if (auto *error = filename.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto target = destination.empty() ? fs::path{} : destination / relative;
        if (!target.empty())
        {
            fs::create_directories(target.parent_path(), status);
            if (status)
            {
                return Result<void>::failure(
                    {ErrorCode::IoFailure, "Cannot stage UGS payload: " + status.message()});
            }
        }

        auto bytes = target.empty() ? artifacts::measure(source, checkpoint)
                                    : artifacts::copy_verified_file(source, target, checkpoint);
        if (auto *error = bytes.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        files.emplace(std::move(*filename.value_if()), std::move(*bytes.value_if()));
    }
    else if (destination.empty())
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, "Retained UGS payload contains a non-runtime file"});
    }

    return Result<void>::success();
}

Result<artifacts::FileInventory> application_files(const fs::path &published, const fs::path &destination,
                                                   const Checkpoint &checkpoint)
{
    artifacts::FileInventory files;
    std::error_code status;
    const fs::recursive_directory_iterator end;
    for (fs::recursive_directory_iterator entry(published, status); entry != end && !status;
         entry.increment(status))
    {
        auto checked = check_path(published, entry->path());
        if (auto *error = checked.error_if())
        {
            return Result<artifacts::FileInventory>::failure(std::move(*error));
        }

        const auto relative = entry->path().lexically_relative(published);
        const auto kind = entry->status(status);
        if (status)
        {
            break;
        }

        if (fs::is_directory(kind))
        {
            continue;
        }

        if (!fs::is_regular_file(kind))
        {
            return Result<artifacts::FileInventory>::failure(
                {ErrorCode::InvalidInput, "UGS publish contains an unsupported filesystem entry"});
        }

        auto collected = collect_application_file(entry->path(), relative, destination, files, checkpoint);
        if (auto *error = collected.error_if())
        {
            return Result<artifacts::FileInventory>::failure(std::move(*error));
        }
    }

    if (status)
    {
        return Result<artifacts::FileInventory>::failure(
            {ErrorCode::IoFailure, "Cannot inspect or stage UGS payload: " + status.message()});
    }

    return Result<artifacts::FileInventory>::success(std::move(files));
}

} // namespace

Result<artifacts::Manifest> detail::application_manifest(const fs::path &published,
                                                         const fs::path &destination, std::string name,
                                                         const source_control::UgsApplicationSource &source,
                                                         const std::string &version,
                                                         const Checkpoint &checkpoint)
{
    auto runtime = validate_application_runtime(published, version);
    if (auto *error = runtime.error_if())
    {
        return Result<artifacts::Manifest>::failure(std::move(*error));
    }

    auto files = application_files(published, destination, checkpoint);
    if (auto *error = files.error_if())
    {
        return Result<artifacts::Manifest>::failure(std::move(*error));
    }

    artifacts::Origin origin;
    origin.source_provider = artifacts::SourceProvider::Perforce;
    origin.source_revision = std::to_string(source.change);
    origin.source_changelist = source.change;
    origin.source_code_changelist = source.change;
    artifacts::Manifest manifest{
        artifacts::ToolBundle{}, std::move(origin), std::move(*files.value_if()), {}, std::move(name)};
    auto valid = artifacts::validate_manifest(manifest);
    if (auto *error = valid.error_if())
    {
        return Result<artifacts::Manifest>::failure(std::move(*error));
    }

    return Result<artifacts::Manifest>::success(std::move(manifest));
}

} // namespace dh::ugs
