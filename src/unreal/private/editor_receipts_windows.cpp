#include "discovery_internals.hpp"
#include "ugs_editor.hpp"
#include <algorithm>
#include <platform_contracts/bounded_metadata.hpp>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/publication_paths.hpp>

namespace dh::unreal_detail
{
namespace fs = std::filesystem;
namespace metadata = unreal_target_metadata;
using unreal_discovery::lower_ascii;

namespace
{
constexpr auto missing_string = "Missing string in UGS target or module metadata: ";
} // namespace

Result<std::string_view> required_string(const metadata::Fields &fields, std::string_view key)
{
    return json::require_string_field(fields, key, missing_string);
}

Result<metadata::Fields> read_fields(const fs::path &path, std::string &storage)
{
    auto text = platform::read_metadata(path, "Unreal metadata");
    if (auto *error = text.error_if())
    {
        return Result<metadata::Fields>::failure(std::move(*error));
    }

    storage = std::move(*text.value_if());
    return metadata::json_fields(storage);
}

Result<std::string_view> field(const metadata::Fields &fields, std::string_view name)
{
    const auto found = fields.find(name);
    if (found == fields.end())
    {
        return Result<std::string_view>::failure({ErrorCode::InvalidInput, "invalid map<K, T> key"});
    }

    return Result<std::string_view>::success(found->second);
}

Result<void> check_version(const metadata::Fields &version, std::int64_t code)
{
    const auto change = std::to_string(code);
    for (const auto name : {"Changelist", "CompatibleChangelist"})
    {
        const auto observed = version.find(name);
        if (observed == version.end() || observed->second != change)
        {
            return Result<void>::failure(
                {ErrorCode::InvalidState,
                 "Unreal binary version differs from the verified UGS code changelist"});
        }
    }

    return Result<void>::success();
}

Result<std::string> editor_build_id(const fs::path &stage, const source_control::EditorSource &source)
{
    std::string version_text;
    auto version = read_fields(stage / "Engine/Binaries/Win64/UnrealEditor.version", version_text);
    if (auto *error = version.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto checked = check_version(*version.value_if(), source.code_change);
    if (auto *error = checked.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto id = required_string(*version.value_if(), "BuildId");
    if (auto *error = id.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    return Result<std::string>::success(std::string(*id.value_if()));
}

Result<bool> matches_module_manifest(const metadata::Fields &fields, std::string_view build_id)
{
    auto id = required_string(fields, "BuildId");
    if (auto *error = id.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    return Result<bool>::success(*id.value_if() == build_id && fields.contains("Modules"));
}

namespace
{
Result<void> inspect_native_classes(const fs::path &file, std::string_view build_id)
{
    auto classes_file = file;
    classes_file.replace_extension(".uclasses");
    std::error_code status;
    if (fs::exists(classes_file, status))
    {
        std::string classes_text;
        auto classes = read_fields(classes_file, classes_text);
        if (auto *error = classes.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto compatible = matches_module_manifest(*classes.value_if(), build_id);
        if (auto *error = compatible.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (!*compatible.value_if())
        {
            return Result<void>::failure(
                {ErrorCode::InvalidState,
                 "Unreal Editor native class manifest differs from its module manifest"});
        }
    }

    if (status)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Cannot inspect Unreal native class manifest: " + status.message()});
    }

    return Result<void>::success();
}
} // namespace

Result<void> inspect_modules(const fs::path &file, std::string_view build_id,
                             std::set<std::string, std::less<>> &modules)
{
    std::string manifest_text;
    auto manifest = read_fields(file, manifest_text);
    if (auto *error = manifest.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto matches = matches_module_manifest(*manifest.value_if(), build_id);
    if (auto *error = matches.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (!*matches.value_if())
    {
        return Result<void>::failure(
            {ErrorCode::InvalidState, "Unreal Editor module manifest BuildId differs from the editor"});
    }

    auto classes = inspect_native_classes(file, build_id);
    if (auto *error = classes.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    std::error_code status;
    auto entries = field(*manifest.value_if(), "Modules");
    if (auto *error = entries.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto parsed = metadata::json_fields(*entries.value_if());
    if (auto *error = parsed.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    for (const auto &[module, value] : *parsed.value_if())
    {
        auto binary = required_string({{"path", value}}, "path");
        if (auto *error = binary.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto valid = artifacts::validate_path_component(*binary.value_if());
        if (auto *error = valid.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto decoded = platform::path_from_utf8(*binary.value_if());
        if (auto *error = decoded.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto path = file.parent_path() / *decoded.value_if();
        auto extension = platform::path_to_utf8(path.extension());
        if (auto *error = extension.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (lower_ascii(std::move(*extension.value_if())) != ".dll" || !fs::is_regular_file(path, status) ||
            !fs::file_size(path, status) || status)
        {
            return Result<void>::failure(
                {ErrorCode::InvalidState, "A required Unreal Editor module is absent from the UGS payload"});
        }

        modules.emplace(module);
    }

    return Result<void>::success();
}

Result<void> require_binary(const fs::path &stage, const fs::path &relative)
{
    const auto path = stage / relative;
    auto checked = check_ugs_editor_path(stage, path);
    if (auto *error = checked.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    std::error_code status;
    if (!fs::is_regular_file(path, status) || !fs::file_size(path, status) || status)
    {
        auto name = platform::generic_path_to_utf8(relative);
        if (auto *error = name.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        return Result<void>::failure(
            {ErrorCode::NotFound, "Missing required UGS build product: " + *name.value_if()});
    }

    return Result<void>::success();
}

Result<fs::path> receipt_path(const fs::path &stage, const fs::path &project_dir, std::string_view target)
{
    auto filename = platform::path_from_utf8(std::string(target) + ".target");
    if (auto *error = filename.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    const auto project = project_dir / "Binaries/Win64" / *filename.value_if();
    const auto engine = fs::path("Engine/Binaries/Win64") / *filename.value_if();
    std::error_code status;
    const auto in_project = fs::is_regular_file(stage / project, status);
    if (status && status != std::errc::no_such_file_or_directory)
    {
        return Result<fs::path>::failure(
            {ErrorCode::IoFailure, "Cannot inspect UGS receipt: " + status.message()});
    }

    const auto &selected = in_project ? project : engine;
    auto checked = require_binary(stage, selected);
    if (auto *error = checked.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    return Result<fs::path>::success(stage / selected);
}

Result<fs::path> receipt_relative(std::string_view path, const fs::path &project_dir)
{
    for (const auto &[prefix, directory] : {std::pair{std::string_view("$(EngineDir)/"), fs::path("Engine")},
                                            std::pair{std::string_view("$(ProjectDir)/"), project_dir}})
    {
        if (path.starts_with(prefix))
        {
            auto decoded = platform::path_from_utf8(path.substr(prefix.size()));
            if (auto *error = decoded.error_if())
            {
                return Result<fs::path>::failure(std::move(*error));
            }

            const auto &tail = *decoded.value_if();
            if (!tail.is_relative() || tail.has_root_path())
            {
                break;
            }

            for (const auto &part : tail)
            {
                auto name = platform::path_to_utf8(part);
                if (auto *error = name.error_if())
                {
                    return Result<fs::path>::failure(std::move(*error));
                }

                auto valid = artifacts::validate_path_component(*name.value_if());
                if (auto *error = valid.error_if())
                {
                    return Result<fs::path>::failure(std::move(*error));
                }
            }

            return Result<fs::path>::success(directory / tail);
        }
    }

    return Result<fs::path>::failure(
        {ErrorCode::InvalidInput, "UGS receipt references a file outside the stream layout"});
}

Result<void> require_declared_modules(const fs::path &descriptor_path,
                                      const std::set<std::string, std::less<>> &modules)
{
    std::string descriptor_text;
    auto descriptor = read_fields(descriptor_path, descriptor_text);
    if (auto *error = descriptor.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &fields = *descriptor.value_if();
    if (const auto declared = fields.find("Modules"); declared != fields.end())
    {
        auto entries = metadata::json_objects(declared->second);
        if (auto *error = entries.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        for (const auto &module : *entries.value_if())
        {
            auto type = required_string(module, "Type");
            if (auto *error = type.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            const auto value = *type.value_if();
            if (value.starts_with("Runtime") || value.starts_with("Editor") || value == "DeveloperTool")
            {
                auto name = required_string(module, "Name");
                if (auto *error = name.error_if())
                {
                    return Result<void>::failure(std::move(*error));
                }

                if (!modules.contains(*name.value_if()))
                {
                    return Result<void>::failure(
                        {ErrorCode::InvalidState, "The UGS editor is missing a declared project module"});
                }
            }
        }
    }

    return Result<void>::success();
}

Result<void> verify_required_editor_payload(const fs::path &stage, const fs::path &project_dir)
{
    for (const auto *file :
         {"Engine/Binaries/Win64/UnrealEditor.exe", "Engine/Binaries/DotNET/SwarmAgent.exe",
          "Engine/Binaries/DotNET/Ionic.Zip.Reduced.dll", "Engine/Binaries/DotNET/UnrealControls.dll",
          "Engine/Binaries/Win64/zen.exe", "Engine/Binaries/Win64/zenserver.exe",
          "Engine/Binaries/Win64/XGEControlWorker.exe", "Engine/Binaries/Win64/UnrealTraceServer.exe",
          "Engine/Binaries/Win64/UnrealEditor.modules", "Engine/Binaries/Win64/UnrealEditor.uclasses",
          "Engine/Binaries/DotNET/AutomationTool/AutomationTool.dll"})
    {
        auto valid = require_binary(stage, file);
        if (auto *error = valid.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    return require_binary(stage, project_dir / "Intermediate/TargetInfo.json");
}

Result<std::string> verify_ugs_version(const fs::path &stage, const fs::path &project,
                                       std::string_view editor, const EditorSourceEvidence &source)
{
    std::string build_version_text;
    auto build_version = read_fields(stage / "Engine/Build/Build.version", build_version_text);
    if (auto *error = build_version.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto checked = check_version(*build_version.value_if(), source.code_change);
    if (auto *error = checked.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto id = editor_build_id(stage, source);
    if (!id)
    {
        return id;
    }

    auto path = receipt_path(stage, project, editor);
    if (auto *error = path.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    std::string receipt_text;
    auto receipt = read_fields(*path.value_if(), receipt_text);
    if (auto *error = receipt.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto version_entry = field(*receipt.value_if(), "Version");
    if (auto *error = version_entry.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto version = metadata::json_fields(*version_entry.value_if());
    if (auto *error = version.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto observed = required_string(*version.value_if(), "BuildId");
    if (auto *error = observed.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    if (*observed.value_if() != *id.value_if())
    {
        return Result<std::string>::failure(
            {ErrorCode::InvalidState, "Unreal Editor receipt BuildId differs from its binary version"});
    }

    return id;
}

} // namespace dh::unreal_detail
