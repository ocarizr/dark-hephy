#include "adapter_internals.hpp"
#include "target_metadata.hpp"
#include "ugs_editor.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <platform_contracts/bounded_metadata.hpp>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/publication_paths.hpp>
#include <set>
#include <stdexcept>

namespace dh::unreal_detail
{
namespace
{
namespace fs = std::filesystem;
namespace metadata = unreal_target_metadata;

constexpr auto marker_path = "Engine/Build/PrecompiledBinaries.txt";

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

} // namespace

namespace
{
bool editor_extension(std::string_view extension)
{
    constexpr std::string_view allowed[]{".exe",
                                         ".dll",
                                         ".target",
                                         ".uclasses",
                                         ".loadorder",
                                         ".modules",
                                         ".version",
                                         ".uplugin",
                                         ".json",
                                         ".config",
                                         ".manifest",
                                         ".xml",
                                         ".txt",
                                         ".bin",
                                         ".dat",
                                         ".pak",
                                         ".utoc",
                                         ".ucas",
                                         ".sig",
                                         ".locres",
                                         ".locmeta",
                                         ".png",
                                         ".ico",
                                         ".ttf",
                                         ".otf",
                                         ".icudt",
                                         ".metallib",
                                         ".spv",
                                         ".ushaderbytecode",
                                         ".svg",
                                         ".uasset",
                                         ".umap",
                                         ".res",
                                         ".tps",
                                         ".cur",
                                         ".icu",
                                         ".nrm",
                                         ".brk",
                                         ".dict",
                                         ".cfu",
                                         ".cnv",
                                         ".bmp",
                                         ".tga",
                                         ".uexp",
                                         ".ubulk",
                                         ".html",
                                         ".css",
                                         ".js",
                                         ".ttc",
                                         ".pem"};
    return std::ranges::find(allowed, extension) != std::end(allowed);
}

bool embedded_python_extension(std::string_view extension)
{
    constexpr std::string_view python_runtime_extensions[]{
        "",    ".apache", ".bat", ".bsd", ".cat", ".csh", ".ctypes", ".fish", ".ini",
        ".md", ".ps1",    ".py",  ".pyd", ".rst", ".sh",  ".typed",  ".whl"};
    return std::ranges::find(python_runtime_extensions, extension) != std::end(python_runtime_extensions);
}

bool allowed_certificate(std::string_view relative, bool python_path)
{
    return relative == "engine/content/certificates/thirdparty/cacert.pem" ||
           (python_path && relative.ends_with("/win64/lib/site-packages/pip/_vendor/certifi/cacert.pem"));
}

Result<bool> editor_payload_root(std::string_view relative, const fs::path &project_dir)
{
    constexpr std::string_view engine_roots[]{"engine/binaries/", "engine/plugins/", "engine/content/",
                                              "engine/extras/redist/"};
    auto name = platform::generic_path_to_utf8(project_dir);
    if (auto *error = name.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto project = project_dir.empty() ? std::string{} : lower(std::move(*name.value_if())) + "/";
    return Result<bool>::success(
        relative == lower(marker_path) || relative == "engine/build/build.version" ||
        std::ranges::any_of(engine_roots, [&](auto root) { return relative.starts_with(root); }) ||
        relative.starts_with(project + "binaries/") || relative.starts_with(project + "plugins/") ||
        relative.starts_with(project + "content/slate/"));
}

struct EditorPathText
{
    std::string relative;
    std::string extension;
};

Result<EditorPathText> editor_path_text(const fs::path &path)
{
    auto relative_path = platform::generic_path_to_utf8(path);
    if (auto *error = relative_path.error_if())
    {
        return Result<EditorPathText>::failure(std::move(*error));
    }

    auto extension_path = platform::path_to_utf8(path.extension());
    if (auto *error = extension_path.error_if())
    {
        return Result<EditorPathText>::failure(std::move(*error));
    }

    auto relative = lower(std::move(*relative_path.value_if()));
    auto extension = lower(std::move(*extension_path.value_if()));
    return Result<EditorPathText>::success(EditorPathText{std::move(relative), std::move(extension)});
}

} // namespace

Result<bool> ugs_editor_payload_path(const fs::path &path, const fs::path &project_dir)
{
    auto path_text = editor_path_text(path);
    if (auto *error = path_text.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto &[relative, extension] = *path_text.value_if();
    const bool python_path = relative.starts_with("engine/binaries/thirdparty/python3/");
    const bool python_runtime = python_path && embedded_python_extension(extension);
    const bool python_plugin =
        extension == ".py" &&
        relative.starts_with("engine/plugins/experimental/pythonscriptplugin/content/python/");
    const bool standalone_shader = relative.starts_with("engine/shaders/standalonerenderer/") &&
                                   (extension == ".hlsl" || extension == ".glsl");
    if (!python_runtime && !python_plugin && !standalone_shader && !editor_extension(extension))
    {
        return Result<bool>::success(false);
    }

    const auto components = "/" + relative + "/";
    constexpr std::string_view forbidden[]{"/source/",  "/saved/", "/deriveddatacache/",
                                           "/symbols/", "/.git/",  "/private/"};
    if (std::ranges::any_of(forbidden, [&](std::string_view segment) {
            return components.find(segment) != std::string::npos;
        }))
    {
        return Result<bool>::success(false);
    }

    // Only the engine and embedded Python public TLS trust bundles are runtime dependencies.
    if (extension == ".pem" && !allowed_certificate(relative, python_path))
    {
        return Result<bool>::success(false);
    }

    if (components.find("/intermediate/") != std::string::npos)
    {
        return Result<bool>::success(path == project_dir / "Intermediate/TargetInfo.json");
    }

    return standalone_shader ? Result<bool>::success(true) : editor_payload_root(relative, project_dir);
}

namespace
{
Result<void> collect_stage_dependencies(const fs::path &root, const fs::path &work, const fs::path &stage,
                                        const fs::path &project_dir, const fs::path &dotnet,
                                        const std::function<Result<void>()> &checkpoint)
{
    const auto dotnet_runtime = dotnet.parent_path();
    // The source depot need not contain the non-code payload downloaded by GitDependencies.
    for (const auto &directory :
         {fs::path("Engine/Content"), fs::path("Engine/Binaries/DotNET/AutomationTool")})
    {
        auto copied = collect_content(root, work, stage, directory, project_dir, checkpoint);
        if (auto *error = copied.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    for (const auto file :
         {"SwarmAgent.exe.config", "SwarmCoordinator.exe.config", "UnrealWindowsForms.deps.json"})
    {
        auto copied =
            copy_runtime_file(root, work, stage, fs::path("Engine/Binaries/DotNET") / file, checkpoint);
        if (auto *error = copied.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    for (const auto &directory : {dotnet_runtime / "host", dotnet_runtime / "shared"})
    {
        auto copied = collect_content(root, work, stage, directory, project_dir, checkpoint);
        if (auto *error = copied.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    return copy_runtime_file(root, work, stage, dotnet, checkpoint);
}

Result<void> record_editor_product(const fs::path &root, const fs::path &stage, const fs::path &project_dir,
                                   const fs::path &entry, bool regular, std::string_view id,
                                   artifacts::FileInventory &files,
                                   std::set<std::string, std::less<>> &modules,
                                   const std::function<Result<void>()> &checkpoint)
{
    std::error_code status;
    const auto path = entry.lexically_relative(stage);
    auto allowed = ugs_editor_payload_path(path, project_dir);
    if (auto *error = allowed.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (!regular || !*allowed.value_if())
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, "UGS staging contains a private, symbolic or unsupported product"});
    }

    auto name = platform::generic_path_to_utf8(path);
    if (auto *error = name.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (lower(*name.value_if()) != "engine/build/build.version" && fs::exists(root / path, status))
    {
        return Result<void>::failure(
            {ErrorCode::InvalidState, "UGS archive would overwrite a synced workspace file"});
    }

    if (status)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Cannot inspect UGS Editor stage: " + status.message()});
    }

    auto filename = platform::path_to_utf8(path.filename());
    if (auto *error = filename.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (lower(std::move(*filename.value_if())) == "unrealeditor.modules")
    {
        auto checked = inspect_modules(entry, id, modules);
        if (auto *error = checked.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    auto evidence = artifacts::measure(entry, checkpoint);
    if (auto *error = evidence.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    files.emplace(std::move(*name.value_if()), std::move(*evidence.value_if()));
    return Result<void>::success();
}

Result<artifacts::FileInventory> inventory_editor_stage(const fs::path &root, const fs::path &work,
                                                        const fs::path &stage, const fs::path &relative,
                                                        std::string_view id,
                                                        const std::function<Result<void>()> &checkpoint)
{
    artifacts::FileInventory files;
    std::set<std::string, std::less<>> modules;
    std::error_code status;
    const fs::recursive_directory_iterator end;
    for (fs::recursive_directory_iterator entry(stage, status); entry != end && !status;
         entry.increment(status))
    {
        if (checkpoint)
        {
            auto ready = checkpoint();
            if (auto *error = ready.error_if())
            {
                return Result<artifacts::FileInventory>::failure(std::move(*error));
            }
        }

        auto safe = check_ugs_editor_path(stage, entry->path());
        if (auto *error = safe.error_if())
        {
            return Result<artifacts::FileInventory>::failure(std::move(*error));
        }

        const auto kind = entry->status(status);
        if (status)
        {
            break;
        }

        if (fs::is_directory(kind))
        {
            continue;
        }

        auto recorded = record_editor_product(root, stage, relative.parent_path(), entry->path(),
                                              fs::is_regular_file(kind), id, files, modules, checkpoint);
        if (auto *error = recorded.error_if())
        {
            return Result<artifacts::FileInventory>::failure(std::move(*error));
        }
    }

    if (status)
    {
        return Result<artifacts::FileInventory>::failure(
            {ErrorCode::IoFailure, "Cannot inspect UGS Editor stage: " + status.message()});
    }

    auto declared = require_declared_modules(work / relative, modules);
    if (auto *error = declared.error_if())
    {
        return Result<artifacts::FileInventory>::failure(std::move(*error));
    }

    return Result<artifacts::FileInventory>::success(std::move(files));
}
} // namespace

class EditorBundleVerification
{
  public:
    static Result<artifacts::VerifiedProduct> verify(
        const fs::path &root, const fs::path &work, const fs::path &stage, const fs::path &relative,
        const ResolvedBuild &editor, const ResolvedEditorBundle &bundle, const EditorSourceEvidence &source,
        const fs::path &dotnet, const std::function<Result<void>()> &checkpoint)
    {
        if (!editor.target || !bundle.game_target)
        {
            return Result<artifacts::VerifiedProduct>::failure(
                {ErrorCode::InvalidState, "UGS Editor bundle requires qualified targets"});
        }

        const auto project_dir = relative.parent_path();
        auto editor_files =
            collect_runtime(root, work, stage, project_dir, *editor.target, source.code_change, checkpoint);
        if (auto *error = editor_files.error_if())
        {
            return Result<artifacts::VerifiedProduct>::failure(std::move(*error));
        }

        auto game_files = collect_runtime(root, work, stage, project_dir, *bundle.game_target,
                                          source.code_change, checkpoint);
        if (auto *error = game_files.error_if())
        {
            return Result<artifacts::VerifiedProduct>::failure(std::move(*error));
        }

        for (const auto tool : artist_tools)
        {
            auto tool_files =
                collect_runtime(root, work, stage, project_dir, tool, source.code_change, checkpoint);
            if (auto *error = tool_files.error_if())
            {
                return Result<artifacts::VerifiedProduct>::failure(std::move(*error));
            }
        }

        auto dependencies = collect_stage_dependencies(root, work, stage, project_dir, dotnet, checkpoint);
        if (auto *error = dependencies.error_if())
        {
            return Result<artifacts::VerifiedProduct>::failure(std::move(*error));
        }

        auto required = verify_required_editor_payload(stage, project_dir);
        if (auto *error = required.error_if())
        {
            return Result<artifacts::VerifiedProduct>::failure(std::move(*error));
        }

        auto id = verify_ugs_version(stage, project_dir, *editor.target, source);
        if (auto *error = id.error_if())
        {
            return Result<artifacts::VerifiedProduct>::failure(std::move(*error));
        }

        auto marker = write_ugs_editor_text(stage / marker_path, "\n");
        if (auto *error = marker.error_if())
        {
            return Result<artifacts::VerifiedProduct>::failure(std::move(*error));
        }

        auto files = inventory_editor_stage(root, work, stage, relative, *id.value_if(), checkpoint);
        if (auto *error = files.error_if())
        {
            return Result<artifacts::VerifiedProduct>::failure(std::move(*error));
        }

        auto identity = ugs_editor_identity(editor, source.code_change);
        if (auto *error = identity.error_if())
        {
            return Result<artifacts::VerifiedProduct>::failure(std::move(*error));
        }

        auto origin = artifacts::editor_origin(relative, std::move(*identity.value_if()), source,
                                               source.project.revision(), source.project.change,
                                               source.project.code_change, source.stream_change);
        if (auto *error = origin.error_if())
        {
            return Result<artifacts::VerifiedProduct>::failure(std::move(*error));
        }

        artifacts::Manifest manifest{artifacts::EditorBundle{},
                                     std::move(*origin.value_if()),
                                     std::move(*files.value_if()),
                                     {},
                                     bundle.name};
        return Result<artifacts::VerifiedProduct>::success(
            artifacts::VerifiedProduct(std::move(manifest), stage, false, {}));
    }
};

Result<artifacts::VerifiedProduct> verify_editor_stage(
    const fs::path &root, const fs::path &work, const fs::path &stage, const fs::path &relative,
    const ResolvedBuild &editor, const ResolvedEditorBundle &bundle, const EditorSourceEvidence &source,
    const fs::path &dotnet, const std::function<Result<void>()> &checkpoint)
{
    return EditorBundleVerification::verify(root, work, stage, relative, editor, bundle, source, dotnet,
                                            checkpoint);
}
} // namespace dh::unreal_detail
