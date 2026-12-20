#ifdef _WIN32
#include "darkhephy/platform_contracts/legacy/paths.hpp"
#include "unreal_detail.hpp"
#include "unreal_target_metadata.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <darkhephy/models/path_text.hpp>
#include <fstream>
#include <iterator>
#include <set>
#include <stdexcept>

namespace dh::unreal_detail
{
namespace
{
namespace fs = std::filesystem;
namespace metadata = unreal_target_metadata;

constexpr std::string_view artist_tools[]{
    "ShaderCompileWorker", "UnrealLightmass",   "InterchangeWorker",      "UnrealPak",
    "UnrealInsights",      "CrashReportClient", "CrashReportClientEditor"};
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

void check_path(const fs::path &root, const fs::path &path)
{
    if (fs::canonical(path) != path || !artifacts::contains_path(root, path))
    {
        throw std::runtime_error("UGS input escapes its root or crosses a linked directory");
    }

    for (const auto &component : path.lexically_relative(root))
    {
        artifacts::validate_path_component(utf8(component));
    }
}

void write_text(const fs::path &path, std::string_view data)
{
    std::ofstream file(path, std::ios::binary);
    file.exceptions(std::ios::badbit | std::ios::failbit);
    file << data;
    file.close();
}

std::uint64_t receipt_number(const metadata::Fields &fields, std::string_view key)
{
    return json::unsigned_field(fields, key, "Invalid number in the pinned UGS receipt");
}

std::string_view required_string(const metadata::Fields &fields, std::string_view key)
{
    return json::require_string_field(fields, key, missing_string);
}

std::string pinned_receipt(const fs::path &root, const fs::path &output, const fs::path &receipt,
                           std::string_view pin)
{
    if (!receipt.is_absolute() || fs::canonical(receipt) != receipt ||
        artifacts::contains_physical_path(root, receipt) ||
        artifacts::contains_physical_path(output.parent_path(), receipt))
    {
        throw std::invalid_argument("UGS resume requires a bounded receipt outside the source and run roots");
    }

    const auto text = metadata::read(receipt);
    if (text.size() != fs::file_size(receipt) || artifacts::sha256(text) != pin)
    {
        throw std::invalid_argument("UGS resume receipt differs from the independent operator SHA-256 pin");
    }

    return text;
}

std::string graph(const ResolvedBuild &editor, const ResolvedEditorBundle &bundle, const fs::path &relative,
                  const fs::path &stage)
{
    auto branch = editor_source(bundle).branch;
    std::ranges::replace(branch, '/', '+');
    const auto change = std::to_string(editor_source(bundle).code_change);
    const auto project = build_graph_attribute(generic_path_utf8(relative));
    std::string result = "<BuildGraph xmlns=\"http://www.epicgames.com/BuildGraph\">"
                         "<Agent Name=\"Windows producer\" Type=\"Win64\"><Node Name=\"Build UGS payload\">"
                         "<SetVersion Change=\"" +
                         change + "\" CompatibleChange=\"" + change + "\" Branch=\"" +
                         build_graph_attribute(branch) + "\" Licensee=\"true\" Promoted=\"false\"/>";
    const auto compile = [&](std::string_view target, bool project_target) {
        result +=
            "<Compile Target=\"" + build_graph_attribute(target) +
            "\" Platform=\"Win64\" Configuration=\"Development\""
            " Tag=\"#Products\" AllowXGE=\"false\" Arguments=\"-NoUBA -NoUBTMakefiles -SetResourceVersions\"";
        if (project_target)
        {
            result += " Project=\"" + project + "\"";
        }

        result += "/>";
    };

    compile(*editor.target, true);
    compile(*bundle.game_target, true);
    for (const auto tool : artist_tools)
    {
        compile(tool, false);
    }

    result += "<QueryTargets ProjectFile=\"" + project +
              "\" Tag=\"#Targets\"/>"
              "<Tag "
              "Files=\"Engine/Build/Build.version;Engine/Binaries/Win64/XGEControlWorker.exe;Engine/Binaries/"
              "Win64/UnrealTraceServer.exe;"
              "Engine/Binaries/Win64/zen.exe;Engine/Binaries/Win64/zenserver.exe;"
              "Engine/Binaries/DotNET/Swarm*.dll;"
              "Engine/Binaries/DotNET/Swarm*.exe;"
              "Engine/Binaries/DotNET/AgentInterface.dll;Engine/Binaries/DotNET/Ionic.Zip.Reduced.dll;"
              "Engine/Binaries/DotNET/UnrealControls.dll;Engine/Binaries/DotNET/UnrealWindowsForms.dll\" "
              "With=\"#Support\"/>"
              "<Tag Files=\"#Products;#Support\" Except=\".../Intermediate/...;.../*.pdb;.../*.ipdb;"
              ".../*.iobj;.../*.map;.../*.objpaths;.../*.lib;.../*.exp;.../*.obj;.../*.ilk;.../*.dbg;.../"
              "*.dSYM/...\""
              " With=\"#Payload\"/>"
              "<Copy Files=\"#Payload;#Targets\" From=\"$(RootDir)\" To=\"" +
              build_graph_attribute(generic_path_utf8(stage)) + "\"/></Node></Agent></BuildGraph>\n";
    return result;
}

} // namespace

bool ugs_editor_payload_path(const fs::path &path, const fs::path &project_dir)
{
    const auto relative = lower(generic_path_utf8(path));
    const auto extension = lower(utf8(path.extension()));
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
    constexpr std::string_view python_runtime_extensions[]{
        "",    ".apache", ".bat", ".bsd", ".cat", ".csh", ".ctypes", ".fish", ".ini",
        ".md", ".ps1",    ".py",  ".pyd", ".rst", ".sh",  ".typed",  ".whl"};
    const bool python_path = relative.starts_with("engine/binaries/thirdparty/python3/");
    const bool python_runtime = python_path && std::ranges::find(python_runtime_extensions, extension) !=
                                                   std::end(python_runtime_extensions);
    const bool python_plugin =
        extension == ".py" &&
        relative.starts_with("engine/plugins/experimental/pythonscriptplugin/content/python/");
    const bool standalone_shader = relative.starts_with("engine/shaders/standalonerenderer/") &&
                                   (extension == ".hlsl" || extension == ".glsl");
    if (!python_runtime && !python_plugin && !standalone_shader &&
        std::ranges::find(allowed, extension) == std::end(allowed))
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
    const bool python_certifi =
        python_path && relative.ends_with("/win64/lib/site-packages/pip/_vendor/certifi/cacert.pem");
    if (extension == ".pem" && relative != "engine/content/certificates/thirdparty/cacert.pem" &&
        !python_certifi)
    {
        return false;
    }

    if (components.find("/intermediate/") != std::string::npos)
    {
        return path == project_dir / "Intermediate/TargetInfo.json";
    }

    const auto project = project_dir.empty() ? std::string{} : lower(generic_path_utf8(project_dir)) + "/";
    return relative == lower(marker_path) || relative == "engine/build/build.version" || standalone_shader ||
           relative.starts_with("engine/binaries/") || relative.starts_with("engine/plugins/") ||
           relative.starts_with("engine/content/") || relative.starts_with("engine/extras/redist/") ||
           relative.starts_with(project + "binaries/") || relative.starts_with(project + "plugins/") ||
           relative.starts_with(project + "content/slate/");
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
    const auto version = metadata::json_fields(text);
    check_version(version, source.code_change);
    return std::string(required_string(version, "BuildId"));
}

void inspect_modules(const fs::path &file, std::string_view build_id,
                     std::set<std::string, std::less<>> &modules)
{
    const auto text = metadata::read(file);
    const auto manifest = metadata::json_fields(text);
    if (required_string(manifest, "BuildId") != build_id || !manifest.contains("Modules"))
    {
        throw std::runtime_error("Unreal Editor module manifest BuildId differs from the editor");
    }

    auto classes_file = file;
    classes_file.replace_extension(".uclasses");
    if (fs::exists(classes_file))
    {
        const auto classes_text = metadata::read(classes_file);
        const auto classes = metadata::json_fields(classes_text);
        if (required_string(classes, "BuildId") != build_id || !classes.contains("Modules"))
        {
            throw std::runtime_error("Unreal Editor native class manifest differs from its module manifest");
        }
    }

    for (const auto &[module, value] : metadata::json_fields(manifest.at("Modules")))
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
    check_path(stage, path);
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
    check_path(work, work / relative);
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
        check_path(root, original);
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

    check_path(work, work / directory);
    for (const auto &entry : fs::recursive_directory_iterator(work / directory))
    {
        checkpoint();
        check_path(work, entry.path());
        const auto relative = entry.path().lexically_relative(work);
        if (entry.is_regular_file() && ugs_editor_payload_path(relative, project_dir))
        {
            copy_runtime_file(root, work, stage, relative, checkpoint);
        }
    }
}

void collect_runtime(const fs::path &root, const fs::path &work, const fs::path &stage,
                     const fs::path &project_dir, std::string_view target, std::int64_t code,
                     const std::function<void()> &checkpoint)
{
    const auto text = metadata::read(receipt_path(stage, project_dir, target));
    const auto receipt = metadata::json_fields(text);
    if (required_string(receipt, "TargetName") != target || required_string(receipt, "Platform") != "Win64" ||
        required_string(receipt, "Configuration") != "Development")
    {
        throw std::runtime_error("UGS build receipt does not match its requested target");
    }

    check_version(metadata::json_fields(receipt.at("Version")), code);
    require_binary(stage, receipt_relative(required_string(receipt, "Launch"), project_dir));
    for (const auto &product : metadata::json_objects(receipt.at("BuildProducts")))
    {
        const auto type = required_string(product, "Type");
        if (type == "Executable" || type == "DynamicLibrary" || type == "RequiredResource")
        {
            require_binary(stage, receipt_relative(required_string(product, "Path"), project_dir));
        }
    }

    for (const auto &dependency : metadata::json_objects(receipt.at("RuntimeDependencies")))
    {
        if (required_string(dependency, "Type") == "DebugNonUFS")
        {
            continue;
        }

        const auto relative = receipt_relative(required_string(dependency, "Path"), project_dir);
        const auto extension = lower(utf8(relative.extension()));
        if (extension == ".pdb" || extension == ".dbg" || extension == ".map" || extension == ".objpaths")
        {
            continue;
        }

        // Perforce delivers the project descriptor and the tracked Python version helpers.
        const auto path = lower(generic_path_utf8(relative));
        if (extension == ".uproject" || path == "engine/source/thirdparty/python3/pythonversions.txt" ||
            path == "engine/source/thirdparty/python3/pythonversions.bat" ||
            path == "engine/source/thirdparty/python3/python_versions.sh")
        {
            require_binary(work, relative);
            continue;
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
}

void run_tool(const fs::path &exe, const std::vector<std::string> &args, const fs::path &work,
              const fs::path &log, const UnrealProcessContext &process)
{
    if (!fs::is_regular_file(exe) || launch(exe, args, process, log, 0, work) != 0)
    {
        throw std::runtime_error("UGS producer command failed. See the private " + utf8(log.filename()));
    }
}

void prepare_ugs_dependencies(const fs::path &root, const fs::path &work, const fs::path &log,
                              const UnrealProcessContext &process)
{
    auto dependencies = process;
    dependencies.environment["UE_GITDEPS_ARGS"] = fs::path{};
    std::vector<std::string> dependency_args{"--root=" + utf8(work)};
    if (const auto *configured = std::getenv("UE_GITDEPS"); configured && *configured)
    {
        const auto cache_path = from_utf8(configured);
        if (!cache_path.is_absolute())
        {
            throw std::invalid_argument("The operator GitDependencies cache must be an absolute path");
        }

        const auto cache = fs::canonical(cache_path);
        if (!fs::is_directory(cache) || artifacts::contains_path(root, cache) ||
            artifacts::contains_path(cache, root) || artifacts::contains_path(work, cache) ||
            artifacts::contains_path(cache, work))
        {
            throw std::invalid_argument(
                "The operator GitDependencies cache must be separate from source checkouts");
        }

        dependency_args.emplace_back("--cache=" + utf8(cache));
    }
    else
    {
        dependency_args.emplace_back("--no-cache");
    }

    run_tool(work / "Engine/Binaries/DotNET/GitDependencies/win-x64/GitDependencies.exe", dependency_args,
             work, log, dependencies);
}

} // namespace

static artifacts::Origin editor_origin(const fs::path &relative, build::Identity identity,
                                       const source_control::EditorSource &source,
                                       std::optional<std::string> revision,
                                       std::optional<std::int64_t> change, std::optional<std::int64_t> code,
                                       std::int64_t stream)
{
    return {.project = utf8(relative.stem()),
            .build = std::move(identity),
            .engine_revision = source.engine.revision,
            .source_provider = artifacts::SourceProvider::Perforce,
            .source_revision = std::move(revision),
            .source_changelist = change,
            .source_code_changelist = code,
            .engine_import_changelist = source.engine.change,
            .engine_import_sha256 = source.engine.attestation_sha256,
            .engine_build_changelist = source.code_change,
            .stream_changelist = stream,
            .editor_code_changelist = source.code_change,
            .editor_stream_sha256 = artifacts::sha256(source.branch),
            .editor_inputs_sha256 = source.build_inputs_sha256};
}

class EditorBundleVerification
{
  public:
    static artifacts::VerifiedProduct verify(const fs::path &root, const fs::path &work,
                                             const fs::path &stage, const fs::path &relative,
                                             const ResolvedBuild &editor, const ResolvedEditorBundle &bundle,
                                             const fs::path &dotnet, const std::function<void()> &checkpoint)
    {
        const auto project_dir = relative.parent_path();
        const auto &source = editor_source(bundle);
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
        check_version(metadata::json_fields(build_version), source.code_change);
        const auto id = editor_build_id(stage, source);
        const auto editor_receipt_text = metadata::read(receipt_path(stage, project_dir, *editor.target));
        const auto version = metadata::json_fields(metadata::json_fields(editor_receipt_text).at("Version"));
        if (required_string(version, "BuildId") != id)
        {
            throw std::runtime_error("Unreal Editor receipt BuildId differs from its binary version");
        }

        write_text(stage / marker_path, "\n");
        artifacts::FileInventory files;
        std::set<std::string, std::less<>> modules;
        for (const auto &entry : fs::recursive_directory_iterator(stage))
        {
            checkpoint();
            check_path(stage, entry.path());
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

        const auto descriptor_text = metadata::read(work / relative);
        const auto descriptor = metadata::json_fields(descriptor_text);
        if (const auto declared = descriptor.find("Modules"); declared != descriptor.end())
        {
            for (const auto &module : metadata::json_objects(declared->second))
            {
                const auto type = required_string(module, "Type");
                if ((type.starts_with("Runtime") || type.starts_with("Editor") || type == "DeveloperTool") &&
                    !modules.contains(required_string(module, "Name")))
                {
                    throw std::runtime_error("The UGS editor is missing a declared project module");
                }
            }
        }

        auto identity = editor.identity(unreal_provider);
        identity.engine_build = "5.9.0-" + std::to_string(source.code_change);
        artifacts::Manifest manifest{artifacts::EditorBundle{},
                                     editor_origin(relative, std::move(identity), source,
                                                   source.project.revision(), source.project.change,
                                                   source.project.code_change, source.stream_change),
                                     std::move(files),
                                     {},
                                     bundle.name};
        return artifacts::VerifiedProduct(std::move(manifest), stage, false, {});
    }
};

bool matches_editor_project(const metadata::Fields &fields, const source_control::EditorSource &source,
                            std::string_view name, std::uint64_t project_cl, std::uint64_t stream_cl)
{
    return receipt_number(fields, "schema") == 1 &&
           json::match_string_fields(fields,
                                     {{"product", "editor_bundle"},
                                      {"format", "ugs"},
                                      {"name", name},
                                      {"source_provider", "perforce"},
                                      {"source_revision", std::to_string(project_cl)}},
                                     missing_string) &&
           project_cl > 0 && project_cl <= stream_cl && source.project.change &&
           project_cl <= static_cast<std::uint64_t>(*source.project.change) &&
           stream_cl <= static_cast<std::uint64_t>(source.stream_change) &&
           stream_cl >= static_cast<std::uint64_t>(source.code_change) &&
           receipt_number(fields, "editor_code_changelist") ==
               static_cast<std::uint64_t>(source.code_change) &&
           receipt_number(fields, "engine_build_changelist") ==
               static_cast<std::uint64_t>(source.code_change);
}

bool matches_editor_import(const metadata::Fields &fields, const source_control::EditorSource &source,
                           std::string_view stream_hash)
{
    return receipt_number(fields, "engine_import_changelist") ==
               static_cast<std::uint64_t>(source.engine.change) &&
           json::match_string_fields(fields,
                                     {{"engine_revision", source.engine.revision},
                                      {"engine_import_sha256", source.engine.attestation_sha256},
                                      {"editor_stream_sha256", stream_hash},
                                      {"editor_inputs_sha256", source.build_inputs_sha256}},
                                     missing_string);
}

bool matches_editor_variant(const metadata::Fields &build, std::string_view target,
                            std::string_view engine_build, std::string_view provider)
{
    return json::match_string_fields(build,
                                     {{"target", target},
                                      {"engine_build", engine_build},
                                      {"engine", provider},
                                      {"role", "editor"},
                                      {"configuration", "development"},
                                      {"platform", "windows"},
                                      {"architecture", "x64"}},
                                     missing_string);
}

static artifacts::FileInventory retained_editor_files(const metadata::Fields &fields, const fs::path &root,
                                                      const fs::path &project_dir,
                                                      const std::function<void()> &checkpoint)
{
    artifacts::FileInventory files;
    for (const auto &row : metadata::json_objects(fields.at("files")))
    {
        checkpoint();
        const auto path = required_string(row, "path");
        const auto local = from_utf8(path);
        if (!ugs_editor_payload_path(local, project_dir) ||
            (path != "Engine/Build/Build.version" && fs::exists(root / local)) ||
            !files
                 .emplace(path, artifacts::FileEvidence{receipt_number(row, "bytes"),
                                                        std::string(required_string(row, "sha256"))})
                 .second)
        {
            throw std::invalid_argument("Retained UGS Editor inventory conflicts with the workspace");
        }
    }

    if (!files.contains(marker_path) || !files.contains("Engine/Build/Build.version") ||
        !files.contains(generic_path_utf8(project_dir / "Intermediate/TargetInfo.json")))
    {
        throw std::invalid_argument("Retained UGS archive lacks the selected project's version metadata");
    }

    return files;
}

std::pair<artifacts::ZipExport, artifacts::ArchiveVersion> resume_ugs_editor(
    const fs::path &source_root, const fs::path &project, const ResolvedBuild &editor,
    const ResolvedEditorBundle &bundle, const fs::path &output, const fs::path &receipt,
    std::string_view receipt_pin, const std::function<void()> &checkpoint,
    source_control::InspectEditor inspect)
{
    const auto root = fs::canonical(source_root);
    if (!bundle.source || !editor.target || !bundle.game_target ||
        editor.editor_code_changelist != editor_source(bundle).code_change ||
        inspect_ugs_source(project, root, inspect) != editor_source(bundle))
    {
        throw std::runtime_error("UGS resume requires the verified planned Editor source");
    }

    const auto &source = editor_source(bundle);
    const auto text = pinned_receipt(root, output, receipt, receipt_pin);
    const auto fields = metadata::json_fields(text);
    const auto build = metadata::json_fields(fields.at("identity"));
    const auto zip = metadata::json_fields(fields.at("archive"));
    const auto filename = artifacts::zip_filename(bundle.name);
    const auto relative = fs::canonical(project).lexically_relative(root);
    const auto project_dir = relative.parent_path();
    const auto stream_hash = artifacts::sha256(source.branch);
    auto build_identity = editor.identity(unreal_provider);
    build_identity.engine_build = "5.9.0-" + std::to_string(source.code_change);
    const auto stream_cl = receipt_number(fields, "stream_changelist");
    const auto project_cl = receipt_number(fields, "source_changelist");
    if (!matches_editor_project(fields, source, bundle.name, project_cl, stream_cl) ||
        !matches_editor_import(fields, source, stream_hash) ||
        !matches_editor_variant(build, *build_identity.target, *build_identity.engine_build,
                                unreal_provider) ||
        required_string(zip, "name") != filename)
    {
        throw std::invalid_argument("Retained UGS Editor receipt conflicts with the verified inputs");
    }

    auto files = retained_editor_files(fields, root, project_dir, checkpoint);
    const artifacts::Manifest manifest{
        artifacts::EditorBundle{},
        editor_origin(relative, std::move(build_identity), source, std::to_string(project_cl),
                      static_cast<std::int64_t>(project_cl), {}, static_cast<std::int64_t>(stream_cl)),
        std::move(files),
        {},
        bundle.name};
    const auto archive = artifacts::verify_zip_export(
        receipt.parent_path() / artifacts::zip_export_directory / from_utf8(filename), manifest,
        {receipt_number(zip, "bytes"), std::string(required_string(zip, "sha256"))}, checkpoint);
    if (archive.content.sha256 != required_string(fields, "content_sha256") ||
        inspect_ugs_source(project, root, inspect) != source)
    {
        throw std::invalid_argument("UGS Editor archive provenance changed during resume");
    }

    if (!fs::create_directory(output))
    {
        throw std::runtime_error("UGS resume requires a fresh run step directory");
    }

    write_text(output / "editor-bundle.json", text);
    write_text(output / "archive-reuse.json",
               "{\"sha256\":" + artifacts::json_string(archive.archive.sha256) + "}\n");
    return {archive, artifacts::editor_archive_version(manifest, archive)};
}

artifacts::VerifiedProduct build_ugs_editor(const fs::path &source_root, const fs::path &project,
                                            const ResolvedBuild &editor, const ResolvedEditorBundle &bundle,
                                            const fs::path &output, const UnrealProcessContext &process,
                                            const std::function<void()> &checkpoint,
                                            source_control::InspectEditor inspect)
{
    const auto root = fs::canonical(source_root);
    if (!bundle.source || !editor.target || !bundle.game_target ||
        editor.editor_code_changelist != editor_source(bundle).code_change ||
        inspect_ugs_source(project, root, inspect) != editor_source(bundle))
    {
        throw std::runtime_error("UGS build source changed after planning");
    }

    if (artifacts::contains_path(root, fs::weakly_canonical(output)) || !fs::create_directory(output))
    {
        throw std::runtime_error("UGS requires a fresh producer directory outside the Perforce client");
    }

    const auto work = output / "source";
    const auto stage = output / "stage";
    fs::create_directory(work);
    for (const auto &entry : fs::recursive_directory_iterator(root))
    {
        checkpoint();
        check_path(root, entry.path());
        const auto destination = work / entry.path().lexically_relative(root);
        if (entry.is_directory())
        {
            fs::create_directory(destination);
        }
        else if (entry.is_regular_file())
        {
            artifacts::copy_verified_file(entry.path(), destination, checkpoint);
            fs::permissions(destination, fs::perms::owner_write, fs::perm_options::add);
        }
        else
        {
            throw std::runtime_error("UGS stream copy contains an unsupported filesystem entry");
        }
    }

    if (inspect_ugs_source(project, root, inspect) != editor_source(bundle))
    {
        throw std::runtime_error("UGS source changed while materializing the build directory");
    }

    const auto relative = fs::canonical(project).lexically_relative(root);
    const auto graph_path = output / "editor.xml";
    write_text(graph_path, graph(editor, bundle, relative, stage));
    prepare_ugs_dependencies(root, work, output / "gitdependencies.log", process);
    const auto hosts = bundled_dotnet_hosts(work, HostTarget::Windows);
    if (hosts.size() != 1)
    {
        throw std::runtime_error("UGS requires the pinned Unreal bundled .NET SDK");
    }

    auto scoped = process;
    scoped.environment["DOTNET_ROOT"] = hosts.front().parent_path();
    scoped.environment["DOTNET_ROLL_FORWARD"] = "LatestMajor";
    for (const auto tool : {"UnrealBuildTool", "AutomationTool"})
    {
        const bool automation = std::string_view(tool) == "AutomationTool";
        const auto directory = work / "Engine/Source/Programs" / tool;
        const auto source = (automation ? directory / tool : directory) / (std::string(tool) + ".csproj");
        std::vector<std::string> args{
            "publish", utf8(source), "-c",       "Development",
            "-v",      "quiet",      "--output", utf8(work / "Engine/Binaries/DotNET" / tool)};
        if (automation)
        {
            args.emplace_back("-p:AutomationToolProjectOnly=true");
        }

        run_tool(hosts.front(), args, work, output / (std::string(tool) + ".log"), scoped);
    }

    fs::create_directories(work / "Engine/Intermediate/Build");
    run_tool(hosts.front(),
             {utf8(automation_tool_path(work)), "BuildGraph", "-Script=" + utf8(graph_path),
              "-Target=Build UGS payload", "-NoP4", "-Unattended"},
             work, output / "buildgraph.log", scoped);
    return EditorBundleVerification::verify(root, work, stage, relative, editor, bundle,
                                            hosts.front().lexically_relative(work), checkpoint);
}

namespace
{
constexpr std::string_view app_programs = "Engine/Source/Programs/UnrealGameSync";

bool runtime_path(const fs::path &path)
{
    const auto file = lower(generic_path_utf8(path.filename()));
    const auto ext = lower(generic_path_utf8(path.extension()));
    constexpr std::array forbidden{"cache", "caches", "obj", "source", ".git", ".vs", "secrets"};
    for (const auto &part : path)
    {
        const auto key = lower(generic_path_utf8(part));
        if (std::ranges::find(forbidden, key) != forbidden.end())
        {
            return false;
        }
    }

    if (file == "toolbox.json")
    {
        return true;
    }

    return ext == ".exe" || ext == ".dll" || file.ends_with(".deps.json") ||
           file.ends_with(".runtimeconfig.json");
}

void require_x64_application(const fs::path &path)
{
    std::ifstream file(path, std::ios::binary);
    std::array<unsigned char, 64> dos{};
    file.read(reinterpret_cast<char *>(dos.data()), dos.size());
    const auto offset = static_cast<unsigned>(dos[60]) | (static_cast<unsigned>(dos[61]) << 8) |
                        (static_cast<unsigned>(dos[62]) << 16) | (static_cast<unsigned>(dos[63]) << 24);
    if (!file || dos[0] != 'M' || dos[1] != 'Z' || offset < dos.size())
    {
        throw std::runtime_error("UGS application has an invalid Windows executable header");
    }

    std::array<unsigned char, 6> pe{};
    file.seekg(offset);
    file.read(reinterpret_cast<char *>(pe.data()), pe.size());
    if (!file || pe != std::array<unsigned char, 6>{'P', 'E', 0, 0, 0x64, 0x86})
    {
        throw std::runtime_error("UGS application requires a Win64 executable");
    }
}

void require_informational_version(const fs::path &path, const std::string &version)
{
    std::ifstream input(path, std::ios::binary);
    const std::string bytes{std::istreambuf_iterator<char>(input), {}};
    // The UTF-8 assembly attribute is emitted even when the Windows resource is localized.
    if (bytes.find(version) == bytes.npos)
    {
        throw std::runtime_error("UGS assembly does not contain the expected informational version");
    }
}
} // namespace

class UgsApplicationVerification
{
  public:
    static artifacts::VerifiedProduct stage(const fs::path &published, const fs::path &destination,
                                            std::string name,
                                            const source_control::UgsApplicationSource &source,
                                            const std::string &version,
                                            const std::function<void()> &checkpoint)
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
            if (!fs::is_regular_file(published / name_required) ||
                fs::file_size(published / name_required) == 0)
            {
                throw std::runtime_error("UGS publish is missing required runtime file " +
                                         std::string(name_required));
            }
        }

        for (const auto *file : {"UnrealGameSync.exe", "ugs.exe"})
        {
            require_x64_application(published / file);
        }

        for (const auto *file : {"UnrealGameSync.dll", "ugs.dll"})
        {
            require_informational_version(published / file, version);
        }

        artifacts::FileInventory files;
        for (const auto &entry : fs::recursive_directory_iterator(published))
        {
            check_path(published, entry.path());
            const auto relative = entry.path().lexically_relative(published);
            if (entry.is_directory())
            {
                continue;
            }

            if (!entry.is_regular_file())
            {
                throw std::runtime_error("UGS publish contains an unsupported filesystem entry");
            }

            if (runtime_path(relative))
            {
                if (destination.empty())
                {
                    files.emplace(generic_path_utf8(relative), artifacts::measure(entry.path(), checkpoint));
                }
                else
                {
                    const auto target = destination / relative;
                    fs::create_directories(target.parent_path());
                    files.emplace(generic_path_utf8(relative),
                                  artifacts::copy_verified_file(entry.path(), target, checkpoint));
                }
            }
            else if (destination.empty())
            {
                throw std::runtime_error("Retained UGS payload contains a non-runtime file");
            }
        }

        artifacts::Origin origin;
        origin.source_provider = artifacts::SourceProvider::Perforce;
        origin.source_revision = std::to_string(source.change);
        origin.source_changelist = source.change;
        origin.source_code_changelist = source.change;
        artifacts::Manifest manifest{
            artifacts::ToolBundle{}, std::move(origin), std::move(files), {}, std::move(name)};
        artifacts::validate_manifest(manifest);
        return artifacts::VerifiedProduct(std::move(manifest), destination.empty() ? published : destination,
                                          false, {});
    }
};

std::pair<artifacts::ZipExport, artifacts::ArchiveVersion> resume_ugs_application(
    const fs::path &root, artifacts::UgsChannel channel, const fs::path &output, const fs::path &receipt,
    std::string_view receipt_pin, const std::function<void()> &checkpoint,
    source_control::MaterializeUgsApplication materialize)
{
    const auto text = pinned_receipt(fs::canonical(root), output, receipt, receipt_pin);
    const auto fields = metadata::json_fields(text);
    const auto source = materialize({root, pinned_revision(), {}, checkpoint});
    const auto retained_cl = receipt_number(fields, "ugs_source_changelist");
    const auto archive_channel = required_string(fields, "channel_sha256");
    const auto live = artifacts::ugs_zip_name(artifacts::UgsChannel::Live);
    const auto preview = artifacts::ugs_zip_name(artifacts::UgsChannel::Preview);
    const auto channel_hash = [&](std::string_view name) {
        return artifacts::sha256(source.channel_sha256 + std::string(name));
    };
    if (receipt_number(fields, "schema") != 1 || retained_cl == 0 ||
        retained_cl > static_cast<std::uint64_t>(source.change) ||
        required_string(fields, "inputs_sha256") != source.inputs_sha256 ||
        (archive_channel != channel_hash(live) && archive_channel != channel_hash(preview)))
    {
        throw std::invalid_argument("Retained UGS application receipt conflicts with its verified source");
    }

    auto retained_source = source;
    retained_source.change = static_cast<std::int64_t>(retained_cl);
    auto branch = source.branch;
    std::ranges::replace(branch, '/', '+');
    const auto version = branch + "-CL-" + std::to_string(retained_cl);
    if (required_string(fields, "version") != version)
    {
        throw std::invalid_argument("Retained UGS application version differs from its receipt");
    }

    const auto existing = archive_channel == channel_hash(live) ? live : preview;
    const auto requested = artifacts::ugs_zip_name(channel);
    const auto payload = receipt.parent_path() / "payload";
    const auto product = UgsApplicationVerification::stage(payload, {}, utf8(from_utf8(requested).stem()),
                                                           retained_source, version, checkpoint);
    const auto verified = artifacts::verify_zip_export(
        receipt.parent_path() / artifacts::zip_export_directory / from_utf8(existing), product.manifest(),
        {receipt_number(fields, "archive_bytes"), std::string(required_string(fields, "archive_sha256"))},
        checkpoint);
    if (materialize({root, pinned_revision(), {}, checkpoint}) != source || !fs::create_directory(output))
    {
        throw std::runtime_error("UGS application source changed or resume output is already in use");
    }

    const auto archive =
        requested == existing
            ? verified
            : artifacts::export_zip(product, output / artifacts::zip_export_directory, checkpoint);
    write_text(output / "retained-ugs-update.json", text);
    return {archive, {retained_source.change, {}, channel_hash(requested), source.inputs_sha256}};
}

std::pair<artifacts::ZipExport, artifacts::ArchiveVersion> build_ugs_application(
    const fs::path &root, artifacts::UgsChannel channel, const fs::path &output,
    const UnrealProcessContext &process, const std::function<void()> &checkpoint,
    source_control::MaterializeUgsApplication materialize)
{
    const auto work = output / "w";
    fs::create_directory(output);
    auto source = materialize({root, pinned_revision(), work, checkpoint});

    auto scoped = process;
    for (const auto *name : {"P4PASSWD", "P4TICKETS", "P4TRUST", "DARKHEPHY_P4_PUBLISH_TICKETS",
                             "DARKHEPHY_P4_PUBLISH_MIGRATION", "DARKHEPHY_PROFILE",
                             "CustomBeforeMicrosoftCommonTargets", "CustomAfterMicrosoftCommonTargets"})
    {
        scoped.environment[name] = "";
    }

    prepare_ugs_dependencies(root, work, output / "gitdependencies.log", scoped);
    const auto hosts = bundled_dotnet_hosts(work, HostTarget::Windows);
    if (hosts.size() != 1)
    {
        throw std::runtime_error("UGS application requires the pinned Unreal bundled .NET SDK");
    }

    const auto dotnet_root = hosts.front().parent_path();
    std::vector<fs::path> sdks;
    for (const auto &entry : fs::directory_iterator(dotnet_root / "sdk"))
    {
        const auto candidates = entry.path() / "Sdks";
        if (fs::is_regular_file(candidates / "Microsoft.NET.Sdk/Sdk/Sdk.props"))
        {
            sdks.push_back(candidates);
        }
    }

    if (sdks.size() != 1)
    {
        throw std::runtime_error("UGS application requires exactly one SDK in the pinned Win64 dotnet host");
    }

    scoped.environment["DOTNET_ROOT"] = dotnet_root;
    scoped.environment["MSBuildSDKsPath"] = sdks.front();
    const auto programs = work / from_utf8(app_programs);
    const auto published = output / "published";
    const auto stage = output / "payload";
    std::ranges::replace(source.branch, '/', '+');
    const auto version = source.branch + "-CL-" + std::to_string(source.change);
    for (const auto *name : {"UnrealGameSyncCmd", "UnrealGameSync"})
    {
        const auto command_line = std::string_view(name) == "UnrealGameSyncCmd";
        run_tool(hosts.front(),
                 {"publish", utf8(programs / name / (std::string(name) + ".csproj")), "--output",
                  utf8(published), "--self-contained", "-c", command_line ? "Release" : "ReleaseAutoUpdate",
                  "-r", "win-x64", "-p:Version=5.9.0.0", "-p:InformationalVersion=" + version,
                  "-p:IncludeSourceRevisionInInformationalVersion=false"},
                 work, output / (std::string(name) + ".log"), scoped);
    }

    const auto filename = fs::path(artifacts::ugs_zip_name(channel));
    const auto product = UgsApplicationVerification::stage(published, stage, utf8(filename.stem()), source,
                                                           version, checkpoint);
    const auto archive = artifacts::export_zip(product, output / artifacts::zip_export_directory, checkpoint);
    const artifacts::ArchiveVersion provenance{
        source.change,
        {},
        artifacts::sha256(source.channel_sha256 + generic_path_utf8(filename)),
        source.inputs_sha256};
    std::ofstream receipt(output / "ugs-update.json", std::ios::binary);
    receipt.exceptions(std::ios::badbit | std::ios::failbit);
    receipt << "{\"schema\":1,\"ugs_source_changelist\":" << source.change
            << ",\"version\":" << artifacts::json_string(version)
            << ",\"channel_sha256\":" << artifacts::json_string(provenance.channel_sha256)
            << ",\"inputs_sha256\":" << artifacts::json_string(provenance.inputs_sha256)
            << ",\"archive_sha256\":" << artifacts::json_string(archive.archive.sha256)
            << ",\"archive_bytes\":" << archive.archive.bytes << "}\n";
    receipt.close();
    return {archive, provenance};
}
} // namespace dh::unreal_detail
#endif
