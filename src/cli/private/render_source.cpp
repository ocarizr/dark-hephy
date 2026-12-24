#include "render.hpp"
#include "render_names.hpp"
#include <algorithm>
#include <array>
#include <iomanip>
#include <models/json.hpp>
#include <ostream>

namespace dh::cli
{
namespace fs = std::filesystem;

static Result<void> print_lifecycle_json(std::ostream &out, const EngineLifecycleReport &engine,
                                         const auto &files, const auto &blockers)
{
    using dh::json_string;
    const auto distribution = engine.distribution;
    const auto state = engine.state;
    auto display_1 = display_path(engine.root);
    if (auto *error = display_1.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    out << ",\"engine_lifecycle\":{\"root\":" << json_string(*display_1.value_if())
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
        auto display_2 = display_path(*file);
        if (auto *error = display_2.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        out << ',' << json_string(name) << ':'
            << (file->empty() ? "null" : json_string(*display_2.value_if()));
    }

    out << ",\"dotnet_hosts\":[";
    std::string_view separator;
    for (const auto &path : engine.dotnet_hosts)
    {
        auto display_3 = display_path(path);
        if (auto *error = display_3.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        out << separator << json_string(*display_3.value_if());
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

    return output_status(out);
}

static Result<void> print_lifecycle_text(std::ostream &out, const EngineLifecycleReport &engine,
                                         const auto &files, const auto &blockers)
{
    const auto distribution = engine.distribution;
    const auto state = engine.state;
    auto display_1 = display_path(engine.root);
    if (auto *error = display_1.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    out << "Engine " << distribution << ' ' << state << " (" << *display_1.value_if() << ')';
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
            auto display_2 = display_path(*file);
            if (auto *error = display_2.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            out << name << ' ' << *display_2.value_if() << '\n';
        }
    }

    for (const auto &path : engine.dotnet_hosts)
    {
        auto display_3 = display_path(path);
        if (auto *error = display_3.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        out << "Bundled .NET " << *display_3.value_if() << '\n';
    }

    for (const auto &[name, blocker] : blockers)
    {
        if (!blocker->empty())
        {
            out << name << " requires attention. " << *blocker << '\n';
        }
    }

    return output_status(out);
}

Result<void> print_engine_lifecycle(std::ostream &out, const EngineLifecycleReport &engine, bool json)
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
        auto print_lifecycle_json_result = print_lifecycle_json(out, engine, files, blockers);
        if (auto *error = print_lifecycle_json_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }
    else
    {
        auto print_lifecycle_text_result = print_lifecycle_text(out, engine, files, blockers);
        if (auto *error = print_lifecycle_text_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    return output_status(out);
}

Result<void> print_project_source(std::ostream &out, const SourceSnapshot &snapshot, bool json)
{
    auto label = application::snapshot_state(snapshot);
    if (auto *error = label.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto state = *label.value_if();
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
        return output_status(out);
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

    return output_status(out);
}

Result<void> print_project_source(std::ostream &out, const GitWorkspace &workspace, bool json)
{
    const auto label = cleanliness_name(workspace.cleanliness);
    if (const auto *error = label.error_if())
    {
        return Result<void>::failure({ErrorCode::InvalidInput, error->message});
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
        return output_status(out);
    }

    out << "Git project source " << state;
    if (workspace.revision)
    {
        out << " at " << *workspace.revision;
    }

    out << '\n';

    return output_status(out);
}
} // namespace dh::cli
