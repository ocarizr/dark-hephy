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

Result<void> print_build(std::ostream &out, const ResolvedBuild &resolved, bool json)
{
    const auto &spec = resolved.specification;
    auto role_label = build::role_name(spec.role);
    if (auto *error = role_label.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &role = *role_label.value_if();
    auto configuration_label = build::configuration_name(spec.configuration);
    if (auto *error = configuration_label.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &configuration = *configuration_label.value_if();
    auto platform_label = build::platform_name(spec.platform);
    if (auto *error = platform_label.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &platform = *platform_label.value_if();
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

    return output_status(out);
}

Result<void> print_package_publication(std::ostream &out, const ResolvedPlan &plan, const ResolvedStep &step,
                                       const PublicationReport &destinations)
{
    if (step.publish)
    {
        const auto &effect = *step.publish;
        std::string destination = "http";
        if (!destinations.is_http(effect.request.store))
        {
            const auto found = destinations.directories.find(effect.request.store);
            if (found == destinations.directories.end())
            {
                return Result<void>::failure(
                    {ErrorCode::InvalidState, "Missing planned artifact store: " + effect.request.store});
            }

            auto path = display_path(found->second);
            if (auto *error = path.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            destination = std::move(*path.value_if());
        }

        out << " package step " << effect.package_step << " -> " << effect.request.store << " ("
            << destination << ')';
        if (const auto &archive = effect.request.archive)
        {
            out << " ZIP (" << (archive->transfer == artifacts::DirectoryTransfer::Move ? "move" : "copy")
                << (archive->latest ? ", latest)" : ")");
        }

        auto print_build_result = print_build(out, *plan.steps()[effect.package_step - 1].build, false);
        if (auto *error = print_build_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto architecture = build::architecture_name(effect.request.planned_build.architecture);
        if (auto *error = architecture.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        out << " (" << effect.request.planned_build.engine << ' ' << *architecture.value_if() << ')';
    }

    return output_status(out);
}

Result<void> print_source(std::ostream &out, const SourceSnapshot *source, const GitWorkspace *workspace,
                          bool json)
{
    if (source)
    {
        return print_project_source(out, *source, json);
    }
    else if (workspace)
    {
        return print_project_source(out, *workspace, json);
    }

    return output_status(out);
}

static Result<void> print_text_deliverables(std::ostream &out, const ResolvedStep &step)
{
    if (const auto &bundle = step.editor_bundle)
    {
        auto filename = artifacts::zip_filename(bundle->name);
        if (auto *error = filename.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        out << " ugs build step " << bundle->build_step << " -> " << *filename.value_if();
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
        out << " ZIP step " << effect.producer_step << " -> @" << effect.store << " (" << effect.destination
            << ')';
    }

    if (step.package.archive)
    {
        if (!step.package.name)
        {
            return Result<void>::failure({ErrorCode::InvalidState, "Missing planned package archive name"});
        }

        auto filename = artifacts::zip_filename(*step.package.name);
        if (auto *error = filename.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        out << " -> " << artifacts::zip_export_directory << '/' << *filename.value_if();
    }

    return output_status(out);
}

static Result<void> print_text_step(std::ostream &out, const ResolvedPlan &plan, const ResolvedStep &step,
                                    const PublicationReport &destinations, bool show_build_specs,
                                    bool administrator)
{
    auto operation = dh::operation_name(step.operation);
    if (auto *error = operation.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    out << *operation.value_if();
    if (show_build_specs && step.build)
    {
        auto print_build_result = print_build(out, *step.build, false);
        if (auto *error = print_build_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    if (step.package.content_policy)
    {
        out << ' ';
        auto print_content_policy_result =
            print_content_policy(out, *step.package.content_policy, !step.package.scenes.empty(), false);
        if (auto *error = print_content_policy_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    auto deliverables = print_text_deliverables(out, step);
    if (auto *error = deliverables.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto print_package_publication_result = print_package_publication(out, plan, step, destinations);
    if (auto *error = print_package_publication_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    out << '\n';
    if (step.operation == Operation::Setup)
    {
        auto print_setup_result = print_setup(out, plan.environment(), false, administrator);
        if (auto *error = print_setup_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    return output_status(out);
}

static Result<void> print_text_plan(std::ostream &out, const dh::ResolvedPlan &plan,
                                    const PublicationReport &destinations,
                                    const EngineLifecycleReport *engine, const SourceSnapshot *source,
                                    bool administrator, const GitWorkspace *workspace)
{
    const bool show_build_specs = application::has_qualified_build(plan.steps());
    if (engine)
    {
        auto print_engine_lifecycle_result = print_engine_lifecycle(out, *engine, false);
        if (auto *error = print_engine_lifecycle_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    auto print_source_result = print_source(out, source, workspace, false);
    if (auto *error = print_source_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto print_environment_result = print_environment(out, plan.environment(), false);
    if (auto *error = print_environment_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (show_build_specs)
    {
        auto host = host_target_name(plan.host());
        if (auto *error = host.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        out << "host " << *host.value_if() << '\n';
    }

    for (const auto &step : plan.steps())
    {
        auto rendered = print_text_step(out, plan, step, destinations, show_build_specs, administrator);
        if (auto *error = rendered.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    return output_status(out);
}

static Result<void> print_step_publication(std::ostream &out, const ResolvedStep &step,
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
            auto path = display_path(destination->second);
            if (auto *error = path.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            out << ",\"path\":" << dh::json_string(*path.value_if());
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

        auto identity = artifacts::identity_json(effect.request.planned_build);
        if (auto *error = identity.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        out << ",\"package_step\":" << effect.package_step << ",\"identity\":" << *identity.value_if();
        if (effect.request.logical_name)
        {
            out << ",\"name\":" << dh::json_string(*effect.request.logical_name);
        }

        out << '}';
    }

    return output_status(out);
}

static Result<void> print_ugs_step(std::ostream &out, const ResolvedStep &step)
{
    if (const auto &bundle = step.editor_bundle)
    {
        auto filename = artifacts::zip_filename(bundle->name);
        if (auto *error = filename.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        out << ",\"editor_bundle\":{\"format\":\"ugs\",\"build_step\":" << bundle->build_step
            << ",\"filename\":" << dh::json_string(*filename.value_if());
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

    return output_status(out);
}

static Result<void> print_json_step_header(std::ostream &out, const ResolvedStep &step)
{
    auto operation = dh::operation_name(step.operation);
    if (auto *error = operation.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    out << "{\"operation\":" << std::quoted(*operation.value_if()) << ",\"required_capabilities\":[";
    std::string_view capability_separator;
    for (const auto capability : step.required_capabilities)
    {
        // Retain the format 1 wire label for the project-default package.
        auto name = capability == Capability::Packaging && step.build && !step.build->target
                        ? Result<std::string_view>::success("development_package")
                        : dh::capability_name(capability);
        if (auto *error = name.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        out << capability_separator << std::quoted(*name.value_if());
        capability_separator = ",";
    }

    out << ']';
    return output_status(out);
}

static Result<void> print_json_step(std::ostream &out, const ResolvedPlan &plan, const ResolvedStep &step,
                                    const PublicationReport &destinations, bool show_build_specs,
                                    bool administrator)
{
    auto header = print_json_step_header(out, step);
    if (auto *error = header.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (show_build_specs && step.build)
    {
        auto print_build_result = print_build(out, *step.build, true);
        if (auto *error = print_build_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    if (!step.package.scenes.empty() || step.package.boot || step.package.strict || step.package.name ||
        step.package.content_policy)
    {
        auto print_package_options_result = print_package_options(out, step.package);
        if (auto *error = print_package_options_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    auto print_ugs_step_result = print_ugs_step(out, step);
    if (auto *error = print_ugs_step_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto print_step_publication_result = print_step_publication(out, step, destinations);
    if (auto *error = print_step_publication_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (step.operation == Operation::Setup)
    {
        auto print_setup_result = print_setup(out, plan.environment(), true, administrator);
        if (auto *error = print_setup_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    out << '}';

    return output_status(out);
}

static Result<void> print_json_plan(std::ostream &out, const dh::ResolvedPlan &plan,
                                    const PublicationReport &destinations,
                                    const EngineLifecycleReport *engine, const SourceSnapshot *source,
                                    bool administrator, const GitWorkspace *workspace)
{
    const bool show_build_specs = application::has_qualified_build(plan.steps());
    auto host = dh::host_target_name(plan.host());
    if (auto *error = host.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    out << "{\"workflow\":" << std::quoted(plan.workflow())
        << ",\"engine_provider\":" << std::quoted(plan.engine().provider)
        << ",\"host_target\":" << std::quoted(*host.value_if());
    if (engine)
    {
        auto print_engine_lifecycle_result = print_engine_lifecycle(out, *engine, true);
        if (auto *error = print_engine_lifecycle_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    auto print_source_result = print_source(out, source, workspace, true);
    if (auto *error = print_source_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto print_environment_result = print_environment(out, plan.environment(), true);
    if (auto *error = print_environment_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    out << ",\"steps\":[";
    std::string_view separator;
    for (const auto &step : plan.steps())
    {
        out << separator;
        auto print_json_step_result =
            print_json_step(out, plan, step, destinations, show_build_specs, administrator);
        if (auto *error = print_json_step_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        separator = ",";
    }

    out << "]}\n";

    return output_status(out);
}

Result<void> print_plan(std::ostream &out, const dh::ResolvedPlan &plan,
                        const PublicationReport &destinations, bool json, const EngineLifecycleReport *engine,
                        const SourceSnapshot *source, bool administrator, const GitWorkspace *workspace)
{
    if (json)
    {
        auto print_json_plan_result =
            print_json_plan(out, plan, destinations, engine, source, administrator, workspace);
        if (auto *error = print_json_plan_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }
    else
    {
        auto print_text_plan_result =
            print_text_plan(out, plan, destinations, engine, source, administrator, workspace);
        if (auto *error = print_text_plan_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    return output_status(out);
}

} // namespace dh::cli
