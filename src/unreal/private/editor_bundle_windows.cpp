#include "adapter_internals.hpp"
#include "target_metadata.hpp"
#include "ugs_editor.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <models/path_text.hpp>
#include <platform_contracts/legacy/paths.hpp>
#include <result/throwing_boundary.hpp>
#include <set>
#include <stdexcept>

namespace dh::unreal_detail
{
namespace
{
namespace fs = std::filesystem;
namespace metadata = unreal_target_metadata;

constexpr auto missing_string = "Missing string in UGS target or module metadata: ";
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

std::string_view required_string(const metadata::Fields &fields, std::string_view key)
{
    return dh::legacy::metadata_or_throw(json::require_string_field(fields, key, missing_string));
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

bool editor_payload_root(std::string_view relative, const fs::path &project_dir)
{
    constexpr std::string_view engine_roots[]{"engine/binaries/", "engine/plugins/", "engine/content/",
                                              "engine/extras/redist/"};
    const auto project = project_dir.empty() ? std::string{} : lower(generic_path_utf8(project_dir)) + "/";
    return relative == lower(marker_path) || relative == "engine/build/build.version" ||
           std::ranges::any_of(engine_roots, [&](auto root) { return relative.starts_with(root); }) ||
           relative.starts_with(project + "binaries/") || relative.starts_with(project + "plugins/") ||
           relative.starts_with(project + "content/slate/");
}
} // namespace

bool ugs_editor_payload_path(const fs::path &path, const fs::path &project_dir)
{
    const auto relative = lower(generic_path_utf8(path));
    const auto extension = lower(utf8(path.extension()));
    const bool python_path = relative.starts_with("engine/binaries/thirdparty/python3/");
    const bool python_runtime = python_path && embedded_python_extension(extension);
    const bool python_plugin =
        extension == ".py" &&
        relative.starts_with("engine/plugins/experimental/pythonscriptplugin/content/python/");
    const bool standalone_shader = relative.starts_with("engine/shaders/standalonerenderer/") &&
                                   (extension == ".hlsl" || extension == ".glsl");
    if (!python_runtime && !python_plugin && !standalone_shader && !editor_extension(extension))
    {
        return false;
    }

    const auto components = "/" + relative + "/";
    for (const auto segment :
         {"/source/", "/saved/", "/deriveddatacache/", "/symbols/", "/.git/", "/private/"})
    {
        if (components.find(segment) != std::string::npos)
        {
            return false;
        }
    }

    // Only the engine and embedded Python public TLS trust bundles are runtime dependencies.
    if (extension == ".pem" && !allowed_certificate(relative, python_path))
    {
        return false;
    }

    if (components.find("/intermediate/") != std::string::npos)
    {
        return path == project_dir / "Intermediate/TargetInfo.json";
    }

    return standalone_shader || editor_payload_root(relative, project_dir);
}

namespace
{
void check_version(const metadata::Fields &version, std::int64_t code)
{
    const auto change = std::to_string(code);
    for (const auto field : {"Changelist", "CompatibleChangelist"})
    {
        const auto observed = version.find(field);
        if (observed == version.end() || observed->second != change)
        {
            throw std::runtime_error("Unreal binary version differs from the verified UGS code changelist");
        }
    }
}

std::string editor_build_id(const fs::path &stage, const source_control::EditorSource &source)
{
    const auto text = metadata::read(stage / "Engine/Binaries/Win64/UnrealEditor.version");
    const auto version = dh::legacy::metadata_or_throw(metadata::json_fields(text));
    check_version(version, source.code_change);
    return std::string(required_string(version, "BuildId"));
}

void inspect_modules(const fs::path &file, std::string_view build_id,
                     std::set<std::string, std::less<>> &modules)
{
    const auto text = metadata::read(file);
    const auto manifest = dh::legacy::metadata_or_throw(metadata::json_fields(text));
    if (required_string(manifest, "BuildId") != build_id || !manifest.contains("Modules"))
    {
        throw std::runtime_error("Unreal Editor module manifest BuildId differs from the editor");
    }

    auto classes_file = file;
    classes_file.replace_extension(".uclasses");
    if (fs::exists(classes_file))
    {
        const auto classes_text = metadata::read(classes_file);
        const auto classes = dh::legacy::metadata_or_throw(metadata::json_fields(classes_text));
        if (required_string(classes, "BuildId") != build_id || !classes.contains("Modules"))
        {
            throw std::runtime_error("Unreal Editor native class manifest differs from its module manifest");
        }
    }

    for (const auto &[module, value] :
         dh::legacy::metadata_or_throw(metadata::json_fields(manifest.at("Modules"))))
    {
        const auto binary = required_string({{"path", value}}, "path");
        artifacts::validate_path_component(binary);
        const auto path = file.parent_path() / from_utf8(binary);
        if (lower(utf8(path.extension())) != ".dll" || !fs::is_regular_file(path) || !fs::file_size(path))
        {
            throw std::runtime_error("A required Unreal Editor module is absent from the UGS payload");
        }

        modules.emplace(module);
    }
}

void require_binary(const fs::path &stage, const fs::path &relative)
{
    const auto path = stage / relative;
    check_ugs_editor_path(stage, path);
    if (!fs::is_regular_file(path) || !fs::file_size(path))
    {
        throw std::runtime_error("Missing required UGS build product: " + generic_path_utf8(relative));
    }
}

fs::path receipt_path(const fs::path &stage, const fs::path &project_dir, std::string_view target)
{
    const auto filename = from_utf8(std::string(target) + ".target");
    const auto project = project_dir / "Binaries/Win64" / filename;
    const auto engine = fs::path("Engine/Binaries/Win64") / filename;
    if (fs::is_regular_file(stage / project))
    {
        require_binary(stage, project);
        return stage / project;
    }

    require_binary(stage, engine);
    return stage / engine;
}

fs::path receipt_relative(std::string_view path, const fs::path &project_dir)
{
    for (const auto &[prefix, directory] : {std::pair{std::string_view("$(EngineDir)/"), fs::path("Engine")},
                                            std::pair{std::string_view("$(ProjectDir)/"), project_dir}})
    {
        if (path.starts_with(prefix))
        {
            const auto tail = from_utf8(path.substr(prefix.size()));
            if (!tail.is_relative() || tail.has_root_path())
            {
                break;
            }

            for (const auto &part : tail)
            {
                artifacts::validate_path_component(utf8(part));
            }

            return directory / tail;
        }
    }

    throw std::runtime_error("UGS receipt references a file outside the stream layout");
}

void copy_runtime_file(const fs::path &root, const fs::path &work, const fs::path &stage,
                       const fs::path &relative, const std::function<void()> &checkpoint)
{
    check_ugs_editor_path(work, work / relative);
    if (lower(utf8(relative.extension())) == ".pem")
    {
        const auto certificates = metadata::read(work / relative);
        if (certificates.find("-----BEGIN CERTIFICATE-----") == certificates.npos ||
            certificates.find("PRIVATE KEY-----") != certificates.npos)
        {
            throw std::runtime_error("UGS TLS runtime dependency is not a public certificate bundle");
        }
    }

    const auto original = root / relative;
    if (fs::exists(original))
    {
        check_ugs_editor_path(root, original);
        if (artifacts::measure(original, checkpoint) != artifacts::measure(work / relative, checkpoint))
        {
            throw std::runtime_error("UGS runtime output would replace a different synced file");
        }

        return;
    }

    const auto destination = stage / relative;
    if (!fs::exists(destination))
    {
        fs::create_directories(destination.parent_path());
        artifacts::copy_verified_file(work / relative, destination, checkpoint);
    }
}

void collect_content(const fs::path &root, const fs::path &work, const fs::path &stage,
                     const fs::path &directory, const fs::path &project_dir,
                     const std::function<void()> &checkpoint)
{
    if (!fs::is_directory(work / directory))
    {
        return;
    }

    check_ugs_editor_path(work, work / directory);
    for (const auto &entry : fs::recursive_directory_iterator(work / directory))
    {
        checkpoint();
        check_ugs_editor_path(work, entry.path());
        const auto relative = entry.path().lexically_relative(work);
        if (entry.is_regular_file() && ugs_editor_payload_path(relative, project_dir))
        {
            copy_runtime_file(root, work, stage, relative, checkpoint);
        }
    }
}

bool synced_editor_dependency(std::string_view extension, std::string_view path)
{
    // Perforce delivers the project descriptor and the tracked Python version helpers.
    return extension == ".uproject" || path == "engine/source/thirdparty/python3/pythonversions.txt" ||
           path == "engine/source/thirdparty/python3/pythonversions.bat" ||
           path == "engine/source/thirdparty/python3/python_versions.sh";
}

void stage_dependency(const fs::path &root, const fs::path &work, const fs::path &stage,
                      const fs::path &project_dir, const metadata::Fields &dependency,
                      const std::function<void()> &checkpoint)
{
    if (required_string(dependency, "Type") == "DebugNonUFS")
    {
        return;
    }

    const auto relative = receipt_relative(required_string(dependency, "Path"), project_dir);
    const auto extension = lower(utf8(relative.extension()));
    if (extension == ".pdb" || extension == ".dbg" || extension == ".map" || extension == ".objpaths")
    {
        return;
    }

    const auto path = lower(generic_path_utf8(relative));
    if (synced_editor_dependency(extension, path))
    {
        require_binary(work, relative);
        return;
    }

    if (!ugs_editor_payload_path(relative, project_dir))
    {
        throw std::runtime_error("Unrecognized Unreal runtime dependency for the UGS payload");
    }

    copy_runtime_file(root, work, stage, relative, checkpoint);
    if (extension == ".uplugin")
    {
        const auto content = relative.parent_path() / "Content";
        if (path == "engine/plugins/experimental/pythonscriptplugin/pythonscriptplugin.uplugin")
        {
            require_binary(work, content / "Python/_unreal_content_lifecycle.py");
        }

        collect_content(root, work, stage, content, project_dir, checkpoint);
    }
}

void collect_runtime(const fs::path &root, const fs::path &work, const fs::path &stage,
                     const fs::path &project_dir, std::string_view target, std::int64_t code,
                     const std::function<void()> &checkpoint)
{
    const auto text = metadata::read(receipt_path(stage, project_dir, target));
    const auto receipt = dh::legacy::metadata_or_throw(metadata::json_fields(text));
    if (required_string(receipt, "TargetName") != target || required_string(receipt, "Platform") != "Win64" ||
        required_string(receipt, "Configuration") != "Development")
    {
        throw std::runtime_error("UGS build receipt does not match its requested target");
    }

    check_version(dh::legacy::metadata_or_throw(metadata::json_fields(receipt.at("Version"))), code);
    require_binary(stage, receipt_relative(required_string(receipt, "Launch"), project_dir));
    for (const auto &product :
         dh::legacy::metadata_or_throw(metadata::json_objects(receipt.at("BuildProducts"))))
    {
        const auto type = required_string(product, "Type");
        if (type == "Executable" || type == "DynamicLibrary" || type == "RequiredResource")
        {
            require_binary(stage, receipt_relative(required_string(product, "Path"), project_dir));
        }
    }

    for (const auto &dependency :
         dh::legacy::metadata_or_throw(metadata::json_objects(receipt.at("RuntimeDependencies"))))
    {
        stage_dependency(root, work, stage, project_dir, dependency, checkpoint);
    }
}

void require_declared_modules(const fs::path &descriptor_path,
                              const std::set<std::string, std::less<>> &modules)
{
    const auto descriptor_text = metadata::read(descriptor_path);
    const auto descriptor = dh::legacy::metadata_or_throw(metadata::json_fields(descriptor_text));
    if (const auto declared = descriptor.find("Modules"); declared != descriptor.end())
    {
        for (const auto &module : dh::legacy::metadata_or_throw(metadata::json_objects(declared->second)))
        {
            const auto type = required_string(module, "Type");
            if ((type.starts_with("Runtime") || type.starts_with("Editor") || type == "DeveloperTool") &&
                !modules.contains(required_string(module, "Name")))
            {
                throw std::runtime_error("The UGS editor is missing a declared project module");
            }
        }
    }
}

} // namespace

class EditorBundleVerification
{
  public:
    static artifacts::VerifiedProduct verify(const fs::path &root, const fs::path &work,
                                             const fs::path &stage, const fs::path &relative,
                                             const ResolvedBuild &editor, const ResolvedEditorBundle &bundle,
                                             const EditorSourceEvidence &source, const fs::path &dotnet,
                                             const std::function<void()> &checkpoint)
    {
        const auto project_dir = relative.parent_path();
        collect_runtime(root, work, stage, project_dir, *editor.target, source.code_change, checkpoint);
        collect_runtime(root, work, stage, project_dir, *bundle.game_target, source.code_change, checkpoint);
        for (const auto tool : artist_tools)
        {
            collect_runtime(root, work, stage, project_dir, tool, source.code_change, checkpoint);
        }

        // The source depot need not contain the non-code payload downloaded by GitDependencies.
        collect_content(root, work, stage, "Engine/Content", project_dir, checkpoint);
        collect_content(root, work, stage, "Engine/Binaries/DotNET/AutomationTool", project_dir, checkpoint);
        for (const auto file :
             {"SwarmAgent.exe.config", "SwarmCoordinator.exe.config", "UnrealWindowsForms.deps.json"})
        {
            copy_runtime_file(root, work, stage, fs::path("Engine/Binaries/DotNET") / file, checkpoint);
        }

        const auto dotnet_runtime = dotnet.parent_path();
        collect_content(root, work, stage, dotnet_runtime / "host", project_dir, checkpoint);
        collect_content(root, work, stage, dotnet_runtime / "shared", project_dir, checkpoint);
        copy_runtime_file(root, work, stage, dotnet, checkpoint);
        require_binary(stage, "Engine/Binaries/Win64/UnrealEditor.exe");
        require_binary(stage, "Engine/Binaries/DotNET/SwarmAgent.exe");
        require_binary(stage, "Engine/Binaries/DotNET/Ionic.Zip.Reduced.dll");
        require_binary(stage, "Engine/Binaries/DotNET/UnrealControls.dll");
        require_binary(stage, "Engine/Binaries/Win64/zen.exe");
        require_binary(stage, "Engine/Binaries/Win64/zenserver.exe");
        require_binary(stage, "Engine/Binaries/Win64/XGEControlWorker.exe");
        require_binary(stage, "Engine/Binaries/Win64/UnrealTraceServer.exe");
        require_binary(stage, "Engine/Binaries/Win64/UnrealEditor.modules");
        require_binary(stage, "Engine/Binaries/Win64/UnrealEditor.uclasses");
        require_binary(stage, "Engine/Binaries/DotNET/AutomationTool/AutomationTool.dll");
        require_binary(stage, project_dir / "Intermediate/TargetInfo.json");
        const auto build_version = metadata::read(stage / "Engine/Build/Build.version");
        check_version(dh::legacy::metadata_or_throw(metadata::json_fields(build_version)),
                      source.code_change);
        const auto id = editor_build_id(stage, source);
        const auto editor_receipt_text = metadata::read(receipt_path(stage, project_dir, *editor.target));
        const auto version = dh::legacy::metadata_or_throw(metadata::json_fields(
            dh::legacy::metadata_or_throw(metadata::json_fields(editor_receipt_text)).at("Version")));
        if (required_string(version, "BuildId") != id)
        {
            throw std::runtime_error("Unreal Editor receipt BuildId differs from its binary version");
        }

        write_ugs_editor_text(stage / marker_path, "\n");
        artifacts::FileInventory files;
        std::set<std::string, std::less<>> modules;
        for (const auto &entry : fs::recursive_directory_iterator(stage))
        {
            checkpoint();
            check_ugs_editor_path(stage, entry.path());
            if (entry.is_directory())
            {
                continue;
            }

            const auto path = entry.path().lexically_relative(stage);
            if (!entry.is_regular_file() || !ugs_editor_payload_path(path, project_dir))
            {
                throw std::runtime_error("UGS staging contains a private, symbolic or unsupported product");
            }

            if (lower(generic_path_utf8(path)) != "engine/build/build.version" && fs::exists(root / path))
            {
                throw std::runtime_error("UGS archive would overwrite a synced workspace file");
            }

            if (lower(utf8(path.filename())) == "unrealeditor.modules")
            {
                inspect_modules(entry.path(), id, modules);
            }

            files.emplace(generic_path_utf8(path), artifacts::measure(entry.path(), checkpoint));
        }

        require_declared_modules(work / relative, modules);

        auto identity = ugs_editor_identity(editor, source.code_change);
        artifacts::Manifest manifest{
            artifacts::EditorBundle{},
            artifacts::editor_origin(relative, std::move(identity), source, source.project.revision(),
                                     source.project.change, source.project.code_change, source.stream_change),
            std::move(files),
            {},
            bundle.name};
        return artifacts::VerifiedProduct(std::move(manifest), stage, false, {});
    }
};

artifacts::VerifiedProduct verify_editor_stage(const fs::path &root, const fs::path &work,
                                               const fs::path &stage, const fs::path &relative,
                                               const ResolvedBuild &editor,
                                               const ResolvedEditorBundle &bundle,
                                               const EditorSourceEvidence &source, const fs::path &dotnet,
                                               const std::function<void()> &checkpoint)
{
    return EditorBundleVerification::verify(root, work, stage, relative, editor, bundle, source, dotnet,
                                            checkpoint);
}
} // namespace dh::unreal_detail
