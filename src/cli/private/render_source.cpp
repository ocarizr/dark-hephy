#include "render.hpp"
#include <algorithm>
#include <array>
#include <iomanip>
#include <models/json.hpp>
#include <models/path_text.hpp>
#include <ostream>

namespace dh::cli
{
namespace fs = std::filesystem;

static void print_lifecycle_json(std::ostream &out, const EngineLifecycleReport &engine, const auto &files,
                                 const auto &blockers)
{
    using dh::json_string;
    const auto distribution = engine.distribution;
    const auto state = engine.state;
    out << ",\"engine_lifecycle\":{\"root\":" << json_string(generic_path_utf8(engine.root))
        << ",\"distribution\":" << json_string(distribution) << ",\"state\":" << json_string(state);
    if (engine.changelist)
    {
        out << ",\"changelist\":" << *engine.changelist;
    }

    if (engine.source_revision)
    {
        out << ",\"source_revision\":" << json_string(*engine.source_revision);
    }

    if (engine.perforce_import)
    {
        out << ",\"source_provider\":\"perforce\",\"import_changelist\":" << engine.perforce_import->change
            << ",\"attestation_sha256\":" << json_string(engine.perforce_import->attestation_sha256);
    }

    if (engine.editor_build_id)
    {
        out << ",\"editor_build_id\":" << json_string(*engine.editor_build_id);
    }

    for (const auto &[name, file] : files)
    {
        out << ',' << json_string(name) << ':'
            << (file->empty() ? "null" : json_string(generic_path_utf8(*file)));
    }

    out << ",\"dotnet_hosts\":[";
    std::string_view separator;
    for (const auto &path : engine.dotnet_hosts)
    {
        out << separator << json_string(generic_path_utf8(path));
        separator = ",";
    }

    out << "],\"blockers\":{";
    separator = "";
    for (const auto &[name, blocker] : blockers)
    {
        if (!blocker->empty())
        {
            out << separator << json_string(name) << ':' << json_string(*blocker);
            separator = ",";
        }
    }

    out << "}}";
}

static void print_lifecycle_text(std::ostream &out, const EngineLifecycleReport &engine, const auto &files,
                                 const auto &blockers)
{
    const auto distribution = engine.distribution;
    const auto state = engine.state;
    out << "Engine " << distribution << ' ' << state << " (" << generic_path_utf8(engine.root) << ')';
    if (engine.changelist)
    {
        out << " CL " << *engine.changelist;
    }

    if (engine.editor_build_id)
    {
        out << " / BuildId " << *engine.editor_build_id;
    }

    if (engine.source_revision)
    {
        out << " revision " << *engine.source_revision;
    }

    if (engine.perforce_import)
    {
        out << " from Perforce import CL " << engine.perforce_import->change;
    }

    out << '\n';
    for (const auto &[name, file] : files)
    {
        if (!file->empty())
        {
            out << name << ' ' << generic_path_utf8(*file) << '\n';
        }
    }

    for (const auto &path : engine.dotnet_hosts)
    {
        out << "Bundled .NET " << generic_path_utf8(path) << '\n';
    }

    for (const auto &[name, blocker] : blockers)
    {
        if (!blocker->empty())
        {
            out << name << " requires attention. " << *blocker << '\n';
        }
    }
}

void print_engine_lifecycle(std::ostream &out, const EngineLifecycleReport &engine, bool json)
{
    const std::array files{
        std::pair{"project_files", &engine.project_files},     std::pair{"editor", &engine.editor},
        std::pair{"editor_command", &engine.editor_command},   std::pair{"build_tool", &engine.build_tool},
        std::pair{"automation_tool", &engine.automation_tool},
    };
    const std::array blockers{
        std::pair{"metadata", &engine.metadata_blocker}, std::pair{"source", &engine.source_blocker},
        std::pair{"compile", &engine.compile_blocker},   std::pair{"editor command", &engine.launch_blocker},
        std::pair{"package", &engine.package_blocker},
    };
    if (json)
    {
        print_lifecycle_json(out, engine, files, blockers);
    }
    else
    {
        print_lifecycle_text(out, engine, files, blockers);
    }
}

void print_project_source(std::ostream &out, const SourceSnapshot &snapshot, bool json)
{
    const auto state = application::snapshot_state(snapshot);
    if (json)
    {
        out << ",\"project_source\":{\"provider\":\"perforce\",\"state\":" << dh::json_string(state);
        if (snapshot.change)
        {
            out << ",\"changelist\":" << *snapshot.change;
        }

        if (snapshot.code_change)
        {
            out << ",\"code_changelist\":" << *snapshot.code_change;
        }

        if (!snapshot.diagnostic.empty())
        {
            out << ",\"diagnostic\":" << dh::json_string(snapshot.diagnostic);
        }

        out << '}';
        return;
    }

    out << "Perforce project source " << state;
    if (snapshot.change)
    {
        out << " at CL " << *snapshot.change;
    }

    if (snapshot.code_change)
    {
        out << ", code CL " << *snapshot.code_change;
    }

    if (!snapshot.diagnostic.empty())
    {
        out << ". " << snapshot.diagnostic;
    }

    out << '\n';
}

void print_project_source(std::ostream &out, const GitWorkspace &workspace, bool json)
{
    const auto label = cleanliness_name(workspace.cleanliness);
    if (const auto *error = label.error_if())
    {
        throw std::invalid_argument(error->message);
    }

    const auto state = *label.value_if();
    if (json)
    {
        out << ",\"project_source\":{\"provider\":\"git\",\"cleanliness\":" << json_string(state);
        if (workspace.revision)
        {
            out << ",\"revision\":" << json_string(*workspace.revision);
        }

        out << '}';
        return;
    }

    out << "Git project source " << state;
    if (workspace.revision)
    {
        out << " at " << *workspace.revision;
    }

    out << '\n';
}
} // namespace dh::cli
