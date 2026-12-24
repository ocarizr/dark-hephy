#include "render.hpp"
#include "render_names.hpp"
#include <algorithm>
#include <array>
#include <iomanip>
#include <models/json.hpp>
#include <models/path_text.hpp>
#include <ostream>

namespace dh::cli
{
namespace fs = std::filesystem;

void print_build(std::ostream &out, const ResolvedBuild &resolved, bool json)
{
    const auto &spec = resolved.specification;
    const auto role = rendered_name(build::role_name(spec.role));
    const auto configuration = rendered_name(build::configuration_name(spec.configuration));
    const auto platform = rendered_name(build::platform_name(spec.platform));
    if (json)
    {
        using dh::json_string;
        out << ",\"build\":{\"role\":" << json_string(role)
            << ",\"configuration\":" << json_string(configuration)
            << ",\"platform\":" << json_string(platform);
        if (resolved.target)
        {
            out << ",\"target\":" << json_string(*resolved.target);
        }

        if (resolved.editor_code_changelist)
        {
            out << ",\"editor_code_changelist\":" << *resolved.editor_code_changelist;
        }

        out << '}';
    }
    else
    {
        out << ' ' << role << ' ' << configuration << " for " << platform;
        if (resolved.target)
        {
            out << " -> " << *resolved.target;
        }
    }
}

void print_package_publication(std::ostream &out, const ResolvedPlan &plan, const ResolvedStep &step,
                               const PublicationReport &destinations)
{
    if (step.publish)
    {
        const auto &effect = *step.publish;
        out << " package step " << effect.package_step << " -> " << effect.request.store << " ("
            << (destinations.is_http(effect.request.store)
                    ? "http"
                    : generic_path_utf8(destinations.directories.at(effect.request.store)))
            << ')';
        if (const auto &archive = effect.request.archive)
        {
            out << " ZIP (" << (archive->transfer == artifacts::DirectoryTransfer::Move ? "move" : "copy")
                << (archive->latest ? ", latest)" : ")");
        }

        print_build(out, *plan.steps()[effect.package_step - 1].build, false);
        out << " (" << effect.request.planned_build.engine << ' '
            << rendered_name(build::architecture_name(effect.request.planned_build.architecture)) << ')';
    }
}

static void print_source(std::ostream &out, const SourceSnapshot *source, const GitWorkspace *workspace,
                         bool json)
{
    if (source)
    {
        print_project_source(out, *source, json);
    }
    else if (workspace)
    {
        print_project_source(out, *workspace, json);
    }
}

static void print_text_plan(std::ostream &out, const dh::ResolvedPlan &plan,
                            const PublicationReport &destinations, const EngineLifecycleReport *engine,
                            const SourceSnapshot *source, bool administrator, const GitWorkspace *workspace)
{
    const bool show_build_specs = application::has_qualified_build(plan.steps());
    if (engine)
    {
        print_engine_lifecycle(out, *engine, false);
    }

    print_source(out, source, workspace, false);

    print_environment(out, plan.environment(), false);
    if (show_build_specs)
    {
        out << "host " << rendered_name(host_target_name(plan.host())) << '\n';
    }

    for (const auto &step : plan.steps())
    {
        out << rendered_name(dh::operation_name(step.operation));
        if (show_build_specs && step.build)
        {
            print_build(out, *step.build, false);
        }

        if (step.package.content_policy)
        {
            out << ' ';
            print_content_policy(out, *step.package.content_policy, !step.package.scenes.empty(), false);
        }

        if (const auto &bundle = step.editor_bundle)
        {
            out << " ugs build step " << bundle->build_step << " -> "
                << rendered_name(artifacts::zip_filename(bundle->name));
            if (bundle->source)
            {
                out << " (code CL " << bundle->source->code_change() << ')';
            }
        }

        if (step.ugs_update)
        {
            out << " -> " << artifacts::ugs_zip_name(*step.ugs_update);
        }

        if (step.archive_publish)
        {
            const auto &effect = *step.archive_publish;
            out << " ZIP step " << effect.producer_step << " -> @" << effect.store << " ("
                << effect.destination << ')';
        }

        if (step.package.archive)
        {
            out << " -> " << artifacts::zip_export_directory << '/'
                << rendered_name(artifacts::zip_filename(step.package.name.value()));
        }

        print_package_publication(out, plan, step, destinations);
        out << '\n';
        if (step.operation == Operation::Setup)
        {
            print_setup(out, plan.environment(), false, administrator);
        }
    }
}

static void print_step_publication(std::ostream &out, const ResolvedStep &step,
                                   const PublicationReport &destinations)
{
    if (step.archive_publish)
    {
        const auto &effect = *step.archive_publish;
        out << ",\"publish\":{\"effect\":\"write\",\"provider\":\"perforce\",\"to\":"
            << dh::json_string(effect.store) << ",\"path\":" << dh::json_string(effect.destination)
            << ",\"producer_step\":" << effect.producer_step << '}';
    }

    if (step.publish)
    {
        const auto &effect = *step.publish;
        out << ",\"publish\":{\"effect\":\"write\",\"provider\":"
            << (destinations.is_http(effect.request.store) ? "\"http\"" : "\"directory\"")
            << ",\"to\":" << dh::json_string(effect.request.store);
        if (const auto destination = destinations.directories.find(effect.request.store);
            destination != destinations.directories.end())
        {
            out << ",\"path\":" << dh::json_string(generic_path_utf8(destination->second));
        }

        if (const auto &archive = effect.request.archive)
        {
            out << ",\"archive\":\"zip\",\"transfer\":"
                << dh::json_string(archive->transfer == artifacts::DirectoryTransfer::Move ? "move" : "copy")
                << ",\"latest\":" << (archive->latest ? "true" : "false");
        }

        if (effect.credential)
        {
            out << ",\"credential\":" << dh::json_string(effect.credential->name);
        }

        out << ",\"package_step\":" << effect.package_step
            << ",\"identity\":" << rendered_name(artifacts::identity_json(effect.request.planned_build));
        if (effect.request.logical_name)
        {
            out << ",\"name\":" << dh::json_string(*effect.request.logical_name);
        }

        out << '}';
    }
}

static void print_ugs_step(std::ostream &out, const ResolvedStep &step)
{
    if (const auto &bundle = step.editor_bundle)
    {
        out << ",\"editor_bundle\":{\"format\":\"ugs\",\"build_step\":" << bundle->build_step
            << ",\"filename\":" << dh::json_string(rendered_name(artifacts::zip_filename(bundle->name)));
        if (bundle->source)
        {
            out << ",\"stream_changelist\":" << bundle->source->stream_change()
                << ",\"code_changelist\":" << bundle->source->code_change();
        }

        out << '}';
    }

    if (step.ugs_update)
    {
        out << ",\"ugs_update\":{\"filename\":" << dh::json_string(artifacts::ugs_zip_name(*step.ugs_update))
            << ",\"channel\":"
            << dh::json_string(*step.ugs_update == artifacts::UgsChannel::Live ? "live" : "preview") << '}';
    }
}

static void print_json_step(std::ostream &out, const ResolvedPlan &plan, const ResolvedStep &step,
                            const PublicationReport &destinations, bool show_build_specs, bool administrator)
{
    out << "{\"operation\":" << std::quoted(rendered_name(dh::operation_name(step.operation)))
        << ",\"required_capabilities\":[";
    std::string_view capability_separator;
    for (const auto capability : step.required_capabilities)
    {
        // Retain the format 1 wire label for the project-default package.
        const auto name = capability == Capability::Packaging && step.build && !step.build->target
                              ? "development_package"
                              : rendered_name(dh::capability_name(capability));
        out << capability_separator << std::quoted(name);
        capability_separator = ",";
    }

    out << ']';
    if (show_build_specs && step.build)
    {
        print_build(out, *step.build, true);
    }

    if (!step.package.scenes.empty() || step.package.boot || step.package.strict || step.package.name ||
        step.package.content_policy)
    {
        print_package_options(out, step.package);
    }

    print_ugs_step(out, step);
    print_step_publication(out, step, destinations);

    if (step.operation == Operation::Setup)
    {
        print_setup(out, plan.environment(), true, administrator);
    }

    out << '}';
}

static void print_json_plan(std::ostream &out, const dh::ResolvedPlan &plan,
                            const PublicationReport &destinations, const EngineLifecycleReport *engine,
                            const SourceSnapshot *source, bool administrator, const GitWorkspace *workspace)
{
    const bool show_build_specs = application::has_qualified_build(plan.steps());
    out << "{\"workflow\":" << std::quoted(plan.workflow())
        << ",\"engine_provider\":" << std::quoted(plan.engine().provider)
        << ",\"host_target\":" << std::quoted(rendered_name(dh::host_target_name(plan.host())));
    if (engine)
    {
        print_engine_lifecycle(out, *engine, true);
    }

    print_source(out, source, workspace, true);

    print_environment(out, plan.environment(), true);
    out << ",\"steps\":[";
    std::string_view separator;
    for (const auto &step : plan.steps())
    {
        out << separator;
        print_json_step(out, plan, step, destinations, show_build_specs, administrator);
        separator = ",";
    }

    out << "]}\n";
}

void print_plan(std::ostream &out, const dh::ResolvedPlan &plan, const PublicationReport &destinations,
                bool json, const EngineLifecycleReport *engine, const SourceSnapshot *source,
                bool administrator, const GitWorkspace *workspace)
{
    if (json)
    {
        print_json_plan(out, plan, destinations, engine, source, administrator, workspace);
    }
    else
    {
        print_text_plan(out, plan, destinations, engine, source, administrator, workspace);
    }
}

void doctor_workflow(std::ostream &out, const ResolvedPlan &plan, const PublicationReport &destinations,
                     bool json, const EngineLifecycleReport *engine, const SourceSnapshot *source,
                     bool administrator, const GitWorkspace *workspace)
{
    const auto &environment = plan.environment();
    if (json)
    {
        print_plan(out, plan, destinations, true, engine, source, administrator, workspace);
        return;
    }

    if (engine)
    {
        print_engine_lifecycle(out, *engine, false);
    }

    print_source(out, source, workspace, false);

    if (application::has_qualified_build(plan.steps()))
    {
        out << "host " << rendered_name(host_target_name(plan.host())) << '\n';
        for (const auto &step : plan.steps())
        {
            if (step.build)
            {
                out << rendered_name(operation_name(step.operation));
                print_build(out, *step.build, false);
                out << '\n';
            }
        }
    }

    if (environment.recipe_version)
    {
        print_environment(out, environment, false);
        if (!environment.engine_setup.empty() || !environment.machine_installs.empty())
        {
            print_setup(out, environment, false, administrator);
        }

        return;
    }

    if (!environment.reason.empty())
    {
        out << environment.reason << '\n';
    }
    else if (environment.requirements.empty() && environment.engine_setup.empty())
    {
        out << "No dependency requirements\n";
    }

    if (!environment.engine_setup.empty())
    {
        out << "Source engine preparation available during setup\n";
        print_setup(out, environment, false, administrator);
    }

    for (const auto &entry : environment.requirements)
    {
        const auto &dependency = entry.dependency;
        const auto state = dependency.inspection.state;
        print_dependency(out, dependency);
        if (!dependency.from_engine && state == environment::InspectionState::incompatible)
        {
            out << ". Use the required dependency version in " << "DARKHEPHY_DEPENDENCY_ROOT";
        }

        out << '\n';
    }
}
} // namespace dh::cli
