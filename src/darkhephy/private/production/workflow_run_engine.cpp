#include "production/publication_run.hpp"
#include "production/workflow_run.hpp"
#include <algorithm>
#include <application/secret_access.hpp>
#include <fstream>
#include <platform_contracts/effects.hpp>
#include <unreal/environment.hpp>
#include <unreal/package_evidence.hpp>

namespace dh::production
{
int WorkflowRun::perform_engine(execution::Step &current)
{
    const auto &step = current.resolved();
    const auto index = current.index();
    const auto product = out / (step_directory_prefix + std::to_string(index));
    if (const auto status = perform_editor_build(current))
    {
        return *status;
    }

    if (environment.recipe_version)
    {
        activate_environment(environment, inspect_source(), process);
        revalidate_capabilities(plan, workflow_adapter(o, file, plan.host()));
        installed = locate_unreal(o, plan.engine(), plan.host(), plan.steps());
        qualify_step(step);
    }

    dh::legacy::value_or_throw(
        verify_package_source(installed->project, step.package, o.providers.project_source));
    const auto requested = publication_products.find(index);
    std::optional<artifacts::VerifiedProduct> verified;
    auto *capture = requested != publication_products.end() || step.package.archive ? &verified : nullptr;
    o.report.path({application::RunPathKind::OperationOutput, product, step.operation});
    auto tools = installed->tools;
    tools.git_workspace = o.git_workspace;
    const auto ports = o.providers.unreal(std::move(tools));
    const bool selected =
        !step.package.scenes.empty() || step.package.boot || step.package.strict.value_or(false);
    const auto observed = ports.probe({installed->tools.root, plan.host(), selected});
    const auto &result = current.run_engine(
        observed, installed->project, product, ports, ports,
        [&](const auto &request, const auto &work) { return ports.run(request, work, capture, process); });
    stop_if_cancelled();
    if (engine_result_failed(result, step.operation, o.report))
    {
        return 1;
    }

    verify_collected_product(result, capture);

    if (step.package.archive)
    {
        const auto archive = dh::legacy::value_or_throw(
            artifacts::export_zip(*verified, product / artifacts::zip_export_directory, check_stop));
        o.report.archive({index, archive.path, archive.archive.bytes, archive.archive.sha256,
                          archive.content.sha256, archive.content_policy});
        if (requested != publication_products.end())
        {
            publication_exports.emplace(index, archive);
        }
    }

    if (requested != publication_products.end())
    {
        requested->second = std::move(verified);
    }

    return 0;
}

} // namespace dh::production
