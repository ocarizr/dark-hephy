#include "adapter_internals.hpp"
#include "ugs_editor.hpp"
#include <result/throwing_boundary.hpp>

#include <algorithm>
#include <fstream>
#include <models/path_text.hpp>
#include <stdexcept>

namespace dh::unreal_detail
{
namespace fs = std::filesystem;

void check_ugs_editor_path(const fs::path &root, const fs::path &path)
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

void write_ugs_editor_text(const fs::path &path, std::string_view data)
{
    std::ofstream file(path, std::ios::binary);
    file.exceptions(std::ios::badbit | std::ios::failbit);
    file << data;
    file.close();
}

namespace
{
std::string graph(const ResolvedBuild &editor, const ResolvedEditorBundle &bundle,
                  const EditorSourceEvidence &source, const fs::path &relative, const fs::path &stage)
{
    auto branch = source.branch;
    std::ranges::replace(branch, '/', '+');
    const auto change = std::to_string(source.code_change);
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

build::Identity ugs_editor_identity(const ResolvedBuild &editor, std::int64_t code_change)
{
    auto identity = dh::legacy::value_or_throw(editor.identity(unreal_provider));
    identity.engine_build = "5.9.0-" + std::to_string(code_change);
    return identity;
}

artifacts::VerifiedProduct build_ugs_editor(const fs::path &source_root, const fs::path &project,
                                            const ResolvedBuild &editor, const ResolvedEditorBundle &bundle,
                                            const fs::path &output, const UnrealProcessContext &process,
                                            const std::function<void()> &checkpoint,
                                            source_control::InspectBoundEditor inspect)
{
    const auto root = fs::canonical(source_root);
    const auto *planned_source = bundle.full_source();
    if (!planned_source || !inspect || !editor.target || !bundle.game_target ||
        editor.editor_code_changelist != planned_source->code_change ||
        dh::legacy::value_or_throw(inspect(project, root)) != *planned_source)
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
        check_ugs_editor_path(root, entry.path());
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

    if (dh::legacy::value_or_throw(inspect(project, root)) != *planned_source)
    {
        throw std::runtime_error("UGS source changed while materializing the build directory");
    }

    const auto relative = fs::canonical(project).lexically_relative(root);
    const auto graph_path = output / "editor.xml";
    write_ugs_editor_text(graph_path, graph(editor, bundle, *planned_source, relative, stage));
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
    return verify_editor_stage(root, work, stage, relative, editor, bundle, *planned_source,
                               hosts.front().lexically_relative(work), checkpoint);
}

} // namespace dh::unreal_detail
