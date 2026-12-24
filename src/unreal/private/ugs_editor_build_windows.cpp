#include "adapter_internals.hpp"
#include "ugs_editor.hpp"

#include <algorithm>
#include <fstream>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/publication_paths.hpp>
#include <stdexcept>

namespace dh::unreal_detail
{
namespace fs = std::filesystem;

Result<void> check_ugs_editor_path(const fs::path &root, const fs::path &path)
{
    std::error_code status;
    if (fs::canonical(path, status) != path || status || !artifacts::contains_path(root, path))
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

Result<void> write_ugs_editor_text(const fs::path &path, std::string_view data)
{
    std::ofstream file(path, std::ios::binary);
    if (!file)
    {
        return Result<void>::failure({ErrorCode::IoFailure, "Cannot open UGS build evidence for writing"});
    }

    file << data;
    file.close();
    if (!file)
    {
        return Result<void>::failure({ErrorCode::IoFailure, "Cannot write UGS build evidence"});
    }

    return Result<void>::success();
}

namespace
{
Result<void> append_graph_compile(std::string &result, std::string_view target, std::string_view project)
{
    auto name = build_graph_attribute(target);
    if (auto *error = name.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    result +=
        "<Compile Target=\"" + *name.value_if() +
        "\" Platform=\"Win64\" Configuration=\"Development\""
        " Tag=\"#Products\" AllowXGE=\"false\" Arguments=\"-NoUBA -NoUBTMakefiles -SetResourceVersions\"";
    if (!project.empty())
    {
        result += " Project=\"" + std::string(project) + "\"";
    }

    result += "/>";
    return Result<void>::success();
}

Result<std::string> graph(const ResolvedBuild &editor, const ResolvedEditorBundle &bundle,
                          const EditorSourceEvidence &source, const fs::path &relative, const fs::path &stage)
{
    auto branch = source.branch;
    std::ranges::replace(branch, '/', '+');
    const auto change = std::to_string(source.code_change);
    auto project_path = platform::generic_path_to_utf8(relative);
    if (auto *error = project_path.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto project = build_graph_attribute(*project_path.value_if());
    if (auto *error = project.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto branch_name = build_graph_attribute(branch);
    if (auto *error = branch_name.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    std::string result = "<BuildGraph xmlns=\"http://www.epicgames.com/BuildGraph\">"
                         "<Agent Name=\"Windows producer\" Type=\"Win64\"><Node Name=\"Build UGS payload\">"
                         "<SetVersion Change=\"" +
                         change + "\" CompatibleChange=\"" + change + "\" Branch=\"" +
                         *branch_name.value_if() + "\" Licensee=\"true\" Promoted=\"false\"/>";
    auto editor_node = append_graph_compile(result, *editor.target, *project.value_if());
    if (auto *error = editor_node.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto game_node = append_graph_compile(result, *bundle.game_target, *project.value_if());
    if (auto *error = game_node.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    for (const auto tool : artist_tools)
    {
        auto tool_node = append_graph_compile(result, tool, {});
        if (auto *error = tool_node.error_if())
        {
            return Result<std::string>::failure(std::move(*error));
        }
    }

    auto stage_path = platform::generic_path_to_utf8(stage);
    if (auto *error = stage_path.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto encoded_stage = build_graph_attribute(*stage_path.value_if());
    if (auto *error = encoded_stage.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    result += "<QueryTargets ProjectFile=\"" + *project.value_if() +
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
              *encoded_stage.value_if() + "\"/></Node></Agent></BuildGraph>\n";
    return Result<std::string>::success(std::move(result));
}
} // namespace

namespace
{
Result<void> materialize_editor_source(const fs::path &root, const fs::path &work,
                                       const std::function<Result<void>()> &checkpoint)
{
    std::error_code status;
    fs::create_directory(work, status);
    if (status)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Cannot create UGS Editor work directory: " + status.message()});
    }

    const fs::recursive_directory_iterator end;
    for (fs::recursive_directory_iterator entry(root, status); entry != end && !status;
         entry.increment(status))
    {
        if (checkpoint)
        {
            auto ready = checkpoint();
            if (auto *error = ready.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }

        auto valid = check_ugs_editor_path(root, entry->path());
        if (auto *error = valid.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto destination = work / entry->path().lexically_relative(root);
        const auto kind = entry->status(status);
        if (status)
        {
            break;
        }

        if (fs::is_directory(kind))
        {
            fs::create_directory(destination, status);
        }
        else if (fs::is_regular_file(kind))
        {
            auto copied = artifacts::copy_verified_file(entry->path(), destination, checkpoint);
            if (auto *error = copied.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            fs::permissions(destination, fs::perms::owner_write, fs::perm_options::add, status);
        }
        else
        {
            return Result<void>::failure(
                {ErrorCode::InvalidInput, "UGS stream copy contains an unsupported filesystem entry"});
        }

        if (status)
        {
            break;
        }
    }

    if (status)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Cannot materialize UGS Editor source: " + status.message()});
    }

    return Result<void>::success();
}

Result<void> build_editor_tools(const fs::path &host, const fs::path &work, const fs::path &output,
                                const UnrealProcessContext &process)
{
    for (const auto tool : {"UnrealBuildTool", "AutomationTool"})
    {
        const bool automation = std::string_view(tool) == "AutomationTool";
        const auto directory = work / "Engine/Source/Programs" / tool;
        const auto source = (automation ? directory / tool : directory) / (std::string(tool) + ".csproj");
        auto project = platform::path_to_utf8(source);
        if (auto *error = project.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto destination = platform::path_to_utf8(work / "Engine/Binaries/DotNET" / tool);
        if (auto *error = destination.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        std::vector<std::string> args{"publish",  *project.value_if(),    "-c", "Development", "-v", "quiet",
                                      "--output", *destination.value_if()};
        if (automation)
        {
            args.emplace_back("-p:AutomationToolProjectOnly=true");
        }

        auto built = run_tool(host, args, work, output / (std::string(tool) + ".log"), process);
        if (auto *error = built.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    return Result<void>::success();
}
} // namespace

Result<build::Identity> ugs_editor_identity(const ResolvedBuild &editor, std::int64_t code_change)
{
    auto identity = editor.identity(unreal_provider);
    if (identity)
    {
        identity.value_if()->engine_build = "5.9.0-" + std::to_string(code_change);
    }

    return identity;
}

namespace
{
Result<fs::path> run_editor_graph(const fs::path &root, const fs::path &work, const fs::path &stage,
                                  const fs::path &relative, const fs::path &output,
                                  const ResolvedBuild &editor, const ResolvedEditorBundle &bundle,
                                  const EditorSourceEvidence &source, const UnrealProcessContext &process)
{
    std::error_code status;
    const auto graph_path = output / "editor.xml";
    auto document = graph(editor, bundle, source, relative, stage);
    if (auto *error = document.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    auto saved = write_ugs_editor_text(graph_path, *document.value_if());
    if (auto *error = saved.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    auto dependencies = prepare_ugs_dependencies(root, work, output / "gitdependencies.log", process);
    if (auto *error = dependencies.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    auto hosts = bundled_dotnet_hosts(work, HostTarget::Windows);
    if (auto *error = hosts.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    if (hosts.value_if()->size() != 1)
    {
        return Result<fs::path>::failure(
            {ErrorCode::Unavailable, "UGS requires the pinned Unreal bundled .NET SDK"});
    }

    const auto &host = hosts.value_if()->front();
    auto scoped = process;
    scoped.environment["DOTNET_ROOT"] = host.parent_path();
    scoped.environment["DOTNET_ROLL_FORWARD"] = "LatestMajor";
    auto tools = build_editor_tools(host, work, output, scoped);
    if (auto *error = tools.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    fs::create_directories(work / "Engine/Intermediate/Build", status);
    if (status)
    {
        return Result<fs::path>::failure(
            {ErrorCode::IoFailure, "Cannot create UGS Editor build directory: " + status.message()});
    }

    auto automation = platform::path_to_utf8(automation_tool_path(work));
    if (auto *error = automation.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    auto script = platform::path_to_utf8(graph_path);
    if (auto *error = script.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    auto built = run_tool(host,
                          {*automation.value_if(), "BuildGraph", "-Script=" + *script.value_if(),
                           "-Target=Build UGS payload", "-NoP4", "-Unattended"},
                          work, output / "buildgraph.log", scoped);
    if (auto *error = built.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    return Result<fs::path>::success(host.lexically_relative(work));
}
} // namespace

namespace
{
Result<void> check_editor_source(source_control::InspectBoundEditor inspect, const fs::path &project,
                                 const fs::path &root, const EditorSourceEvidence &source,
                                 std::string_view changed)
{
    auto initial = inspect(project, root);
    if (auto *error = initial.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*initial.value_if() != source)
    {
        return Result<void>::failure({ErrorCode::Unavailable, std::string(changed)});
    }

    return Result<void>::success();
}
} // namespace

Result<artifacts::VerifiedProduct> build_ugs_editor(
    const fs::path &source_root, const fs::path &project, const ResolvedBuild &editor,
    const ResolvedEditorBundle &bundle, const fs::path &output, const UnrealProcessContext &process,
    const std::function<Result<void>()> &checkpoint, source_control::InspectBoundEditor inspect)
{
    std::error_code status;
    const auto root = fs::canonical(source_root, status);
    if (status)
    {
        return Result<artifacts::VerifiedProduct>::failure(
            {ErrorCode::IoFailure, "Cannot resolve UGS build source: " + status.message()});
    }

    const auto *planned_source = bundle.full_source();
    constexpr auto changed = "UGS build source changed after planning";
    if (!planned_source || !inspect || !editor.target || !bundle.game_target ||
        editor.editor_code_changelist != planned_source->code_change)
    {
        return Result<artifacts::VerifiedProduct>::failure({ErrorCode::Unavailable, changed});
    }

    auto initial = check_editor_source(inspect, project, root, *planned_source, changed);
    if (auto *error = initial.error_if())
    {
        return Result<artifacts::VerifiedProduct>::failure(std::move(*error));
    }

    const auto resolved = fs::weakly_canonical(output, status);
    if (status || artifacts::contains_path(root, resolved) || !fs::create_directory(output, status))
    {
        return Result<artifacts::VerifiedProduct>::failure(
            {ErrorCode::IoFailure, "UGS requires a fresh producer directory outside the Perforce client"});
    }

    const auto work = output / "source";
    const auto stage = output / "stage";
    auto materialized = materialize_editor_source(root, work, checkpoint);
    if (auto *error = materialized.error_if())
    {
        return Result<artifacts::VerifiedProduct>::failure(std::move(*error));
    }

    auto current = check_editor_source(inspect, project, root, *planned_source,
                                       "UGS source changed while materializing the build directory");
    if (auto *error = current.error_if())
    {
        return Result<artifacts::VerifiedProduct>::failure(std::move(*error));
    }

    const auto relative = fs::canonical(project, status).lexically_relative(root);
    if (status)
    {
        return Result<artifacts::VerifiedProduct>::failure(
            {ErrorCode::IoFailure, "Cannot resolve UGS project: " + status.message()});
    }

    auto built =
        run_editor_graph(root, work, stage, relative, output, editor, bundle, *planned_source, process);
    if (auto *error = built.error_if())
    {
        return Result<artifacts::VerifiedProduct>::failure(std::move(*error));
    }

    return verify_editor_stage(root, work, stage, relative, editor, bundle, *planned_source,
                               *built.value_if(), checkpoint);
}

} // namespace dh::unreal_detail
