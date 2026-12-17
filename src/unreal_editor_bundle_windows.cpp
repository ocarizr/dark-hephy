#ifdef _WIN32
#include "paths.hpp"
#include "unreal_detail.hpp"
#include "unreal_target_metadata.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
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
constexpr auto marker_path = "Engine/Build/PrecompiledBinaries.txt";

std::string path_key(const fs::path &path)
{
    const auto value = path.generic_u8string();
    return {value.begin(), value.end()};
}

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

std::string xml(std::string_view value)
{
    std::string result;
    for (const char letter : value)
    {
        switch (letter)
        {
        case '&':
            result += "&amp;";
            break;
        case '<':
            result += "&lt;";
            break;
        case '"':
            result += "&quot;";
            break;
        default:
            if (letter == '$' || letter == ';' || static_cast<unsigned char>(letter) < 32)
            {
                throw std::invalid_argument("Path or branch cannot be represented in the UGS build graph");
            }

            result += letter;
        }
    }

    return result;
}

std::string graph(const ResolvedBuild &editor, const ResolvedEditorBundle &bundle, const fs::path &relative,
                  const fs::path &stage)
{
    auto branch = bundle.source->branch;
    std::ranges::replace(branch, '/', '+');
    const auto change = std::to_string(bundle.source->code_change);
    const auto project = xml(path_key(relative));
    std::string result = "<BuildGraph xmlns=\"http://www.epicgames.com/BuildGraph\">"
                         "<Agent Name=\"Windows producer\" Type=\"Win64\"><Node Name=\"Build UGS payload\">"
                         "<SetVersion Change=\"" +
                         change + "\" CompatibleChange=\"" + change + "\" Branch=\"" + xml(branch) +
                         "\" Licensee=\"true\" Promoted=\"false\"/>";
    const auto compile = [&](std::string_view target, bool project_target) {
        result +=
            "<Compile Target=\"" + xml(target) +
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
              xml(path_key(stage)) + "\"/></Node></Agent></BuildGraph>\n";
    return result;
}

bool payload_path(const fs::path &path, const fs::path &project_dir)
{
    const auto relative = lower(path_key(path));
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
    const bool standalone_shader = relative.starts_with("engine/shaders/standalonerenderer/") &&
                                   (extension == ".hlsl" || extension == ".glsl");
    if (!python_runtime && !standalone_shader && std::ranges::find(allowed, extension) == std::end(allowed))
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

    const auto project = project_dir.empty() ? std::string{} : lower(path_key(project_dir)) + "/";
    return relative == lower(marker_path) || relative == "engine/build/build.version" || standalone_shader ||
           relative.starts_with("engine/binaries/") || relative.starts_with("engine/plugins/") ||
           relative.starts_with("engine/content/") || relative.starts_with("engine/extras/redist/") ||
           relative.starts_with(project + "binaries/") || relative.starts_with(project + "plugins/") ||
           relative.starts_with(project + "content/slate/");
}

std::string_view required_string(const metadata::Fields &fields, std::string_view key)
{
    const auto value = metadata::json_string(fields, key);
    if (!value || value->empty())
    {
        throw std::runtime_error("Missing string in UGS target or module metadata: " + std::string(key));
    }

    return *value;
}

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
        throw std::runtime_error("Missing required UGS build product: " + path_key(relative));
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
        if (entry.is_regular_file() && payload_path(relative, project_dir))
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
        const auto path = lower(path_key(relative));
        if (extension == ".uproject" || path == "engine/source/thirdparty/python3/pythonversions.txt" ||
            path == "engine/source/thirdparty/python3/pythonversions.bat" ||
            path == "engine/source/thirdparty/python3/python_versions.sh")
        {
            require_binary(work, relative);
            continue;
        }

        if (!payload_path(relative, project_dir))
        {
            throw std::runtime_error("Unrecognized Unreal runtime dependency for the UGS payload");
        }

        copy_runtime_file(root, work, stage, relative, checkpoint);
        if (relative.extension() == ".uplugin")
        {
            collect_content(root, work, stage, relative.parent_path() / "Content", project_dir, checkpoint);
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
} // namespace

class EditorBundleVerification
{
  public:
    static artifacts::VerifiedProduct verify(const fs::path &root, const fs::path &work,
                                             const fs::path &stage, const fs::path &relative,
                                             const ResolvedBuild &editor, const ResolvedEditorBundle &bundle,
                                             const fs::path &dotnet, const std::function<void()> &checkpoint)
    {
        const auto project_dir = relative.parent_path();
        const auto &source = *bundle.source;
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
            if (!entry.is_regular_file() || !payload_path(path, project_dir))
            {
                throw std::runtime_error("UGS staging contains a private, symbolic or unsupported product");
            }

            if (lower(path_key(path)) != "engine/build/build.version" && fs::exists(root / path))
            {
                throw std::runtime_error("UGS archive would overwrite a synced workspace file");
            }

            if (lower(utf8(path.filename())) == "unrealeditor.modules")
            {
                inspect_modules(entry.path(), id, modules);
            }

            files.emplace(path_key(path), artifacts::measure(entry.path(), checkpoint));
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
                                     {.project = utf8(relative.stem()),
                                      .build = std::move(identity),
                                      .engine_revision = source.engine.revision,
                                      .source_provider = artifacts::SourceProvider::Perforce,
                                      .source_revision = source.project.revision(),
                                      .source_changelist = source.project.change,
                                      .source_code_changelist = source.project.code_change,
                                      .engine_import_changelist = source.engine.change,
                                      .engine_import_sha256 = source.engine.attestation_sha256,
                                      .engine_build_changelist = source.code_change,
                                      .stream_changelist = source.stream_change,
                                      .editor_code_changelist = source.code_change,
                                      .editor_stream_sha256 = artifacts::sha256(source.branch),
                                      .editor_inputs_sha256 = source.build_inputs_sha256},
                                     std::move(files),
                                     {},
                                     bundle.name};
        return artifacts::VerifiedProduct(std::move(manifest), stage, false, {});
    }
};

artifacts::VerifiedProduct build_ugs_editor(const fs::path &source_root, const fs::path &project,
                                            const ResolvedBuild &editor, const ResolvedEditorBundle &bundle,
                                            const fs::path &output, const UnrealProcessContext &process,
                                            const std::function<void()> &checkpoint)
{
    const auto root = fs::canonical(source_root);
    if (!bundle.source || !editor.target || !bundle.game_target ||
        editor.editor_code_changelist != bundle.source->code_change ||
        source_control::inspect_ugs_source(project, root) != *bundle.source)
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

    if (source_control::inspect_ugs_source(project, root) != *bundle.source)
    {
        throw std::runtime_error("UGS source changed while materializing the build directory");
    }

    const auto relative = fs::canonical(project).lexically_relative(root);
    const auto graph_path = output / "editor.xml";
    write_text(graph_path, graph(editor, bundle, relative, stage));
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
             work, output / "gitdependencies.log", dependencies);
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
constexpr std::array app_msbuild_files{"Directory.Build.props", "Directory.Build.targets",
                                       "Directory.Packages.props"};

std::string prepare_app_msbuild_files(const fs::path &work, const std::function<void()> &checkpoint)
{
    const auto *directory = std::getenv("DARKHEPHY_UGS_MSBUILD_ROOT");
    const auto *pin = std::getenv("DARKHEPHY_UGS_MSBUILD_SHA256");
    const auto source = directory ? from_utf8(directory) : fs::path{};
    if (!source.is_absolute() || !fs::is_directory(source) || !pin)
    {
        throw std::runtime_error(
            "UGS application requires the reviewed, separately pinned Epic root MSBuild files");
    }

    std::string inventory;
    for (const auto *name : app_msbuild_files)
    {
        const auto evidence = artifacts::copy_verified_file(source / name, work / name, checkpoint);
        inventory += evidence.sha256 + '\t' + name + '\n';
    }

    const auto digest = artifacts::sha256(inventory);
    if (digest != pin)
    {
        throw std::runtime_error("UGS root MSBuild files differ from the operator pin");
    }

    return digest;
}

bool runtime_path(const fs::path &path)
{
    const auto file = lower(path_key(path.filename()));
    const auto ext = lower(path_key(path.extension()));
    constexpr std::array forbidden{"cache", "caches", "obj", "source", ".git", ".vs", "secrets"};
    for (const auto &part : path)
    {
        const auto key = lower(path_key(part));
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
                const auto target = destination / relative;
                fs::create_directories(target.parent_path());
                files.emplace(path_key(relative),
                              artifacts::copy_verified_file(entry.path(), target, checkpoint));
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
        return artifacts::VerifiedProduct(std::move(manifest), destination, false, {});
    }
};

std::pair<artifacts::ZipExport, artifacts::ArchiveVersion> build_ugs_application(
    const fs::path &root, artifacts::UgsChannel channel, const fs::path &output,
    const UnrealProcessContext &process, const std::function<void()> &checkpoint)
{
    const auto work = output / "w";
    fs::create_directory(output);
    auto source = source_control::materialize_ugs_application(root, work, checkpoint);
    const auto properties = prepare_app_msbuild_files(work, checkpoint);

    auto scoped = process;
    for (const auto *name : {"P4PASSWD", "P4TICKETS", "P4TRUST", "DARKHEPHY_P4_PUBLISH_TICKETS",
                             "DARKHEPHY_P4_PUBLISH_MIGRATION", "DARKHEPHY_PROFILE", "MSBuildSDKsPath",
                             "CustomBeforeMicrosoftCommonTargets", "CustomAfterMicrosoftCommonTargets"})
    {
        scoped.environment[name] = "";
    }

    const auto dependencies = work / "Engine/Binaries/DotNET/GitDependencies/win-x64/GitDependencies.exe";
    run_tool(dependencies, {"--force", "--no-cache"}, work, output / "gitdependencies.log", scoped);
    const auto hosts = bundled_dotnet_hosts(work, HostTarget::Windows);
    if (hosts.size() != 1)
    {
        throw std::runtime_error("UGS application requires the pinned Unreal bundled .NET SDK");
    }

    scoped.environment["DOTNET_ROOT"] = hosts.front().parent_path();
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
    const artifacts::ArchiveVersion provenance{source.change,
                                               {},
                                               artifacts::sha256(source.channel_sha256 + path_key(filename)),
                                               artifacts::sha256(source.inputs_sha256 + properties)};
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
