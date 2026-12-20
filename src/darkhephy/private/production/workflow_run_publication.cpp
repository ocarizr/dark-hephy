#include "darkhephy/application/secret_access.hpp"
#include "darkhephy/unreal/unreal_environment.hpp"
#include "darkhephy/unreal/unreal_package.hpp"
#include "publication_run.hpp"
#include "workflow_run.hpp"
#include <algorithm>
#include <darkhephy/platform_contracts/effects.hpp>
#include <fstream>

namespace dh::production
{
void WorkflowRun::validate_publications()
{
    size_t ordinal = 0;
    for (const auto &step : plan.steps())
    {
        validate_publication(step, ++ordinal);
    }
}

void WorkflowRun::validate_publication(const ResolvedStep &step, size_t ordinal)
{
    if (step.archive_publish)
    {
        source_control::validate_archive_publication_grant(step.archive_publish->destination, out);
    }

    if (!step.publish)
    {
        return;
    }

    if (!installed)
    {
        throw std::logic_error("Publication requires an installed engine");
    }

    const auto &effect = *step.publish;
    if (destinations.is_http(effect.request.store))
    {
        if (effect.credential && !destinations.defer_destination_access)
        {
            const auto invocation =
                secret_invocation(operator_profile, o.file, plan.workflow(), ordinal, *effect.credential);
            if (invocation.grant.consumer != http_secret_consumer)
            {
                throw std::invalid_argument(secret_denied);
            }
        }
    }
    else
    {
        validate_directory_publication(effect, ordinal);
    }

    publication_products.try_emplace(effect.package_step);
}

void WorkflowRun::validate_directory_publication(const PublishEffect &effect, size_t ordinal) const
{
    const auto &store = destinations.directories.at(effect.request.store);
    const auto &project = installed->project;
    if (!effect.credential)
    {
        if (!destinations.deferred_directory_roots.contains(effect.request.store))
        {
            validate_directory_store(store, project);
        }

        return;
    }

    if (current_host_target() != HostTarget::Windows)
    {
        throw std::invalid_argument("Explicit SMB credentials require Windows");
    }

    if (!platform::fixed_local_path(resolved_out) || !platform::fixed_local_path(fs::canonical(project)) ||
        !platform::fixed_local_path(fs::canonical(o.file)))
    {
        throw std::invalid_argument("Explicit SMB publication requires local project and scratch paths");
    }

    if (!destinations.defer_destination_access)
    {
        secret_invocation(operator_profile, o.file, plan.workflow(), ordinal, *effect.credential);
    }
}

void WorkflowRun::publish_http(const PublishEffect &effect, [[maybe_unused]] const OperatorProfile &current,
                               [[maybe_unused]] size_t index, const artifacts::VerifiedProduct &verified,
                               const artifacts::ZipExport &archive)
{
    const auto &http = file.stores.at(effect.request.store).http.value();
    const auto &grant = destinations.http.at(effect.request.store);
    artifacts::HttpProvider::Bearer bearer;
    if (current_host_target() == HostTarget::Windows)
    {
        if (destinations.defer_destination_access)
        {
            const auto root = from_utf8(grant.receipt_root);
            const auto base = o.file.parent_path();
            if (!platform::fixed_local_path(root) || !fs::is_directory(root) ||
                artifacts::contains_physical_path(base, root) ||
                artifacts::contains_physical_path(root, base))
            {
                throw std::invalid_argument("HTTP publication requires an existing operator receiptRoot");
            }
        }

        if (effect.credential)
        {
            bearer = [&](const auto &use) {
                const auto invocation =
                    secret_invocation(current, o.file, plan.workflow(), index, *effect.credential);
                if (invocation.grant.consumer != http_secret_consumer)
                {
                    throw std::invalid_argument(secret_denied);
                }

                PrivateCredentialResponse response;
                private_credential(invocation, effect.credential->provider, "--http", response, process);
                use(std::wstring_view(response.value.data()));
            };
        }
    }

    auto provider = o.providers.http({http.options, from_utf8(grant.receipt_root),
                                      http_metadata(http.body, verified.manifest(), unreal_package_naming),
                                      grant.idempotency},
                                     archive, std::move(bearer));
    const auto receipt = artifacts::publish_verified(*provider, effect.request, verified, stop_if_cancelled,
                                                     stop_if_cancelled);
    o.report.path({application::RunPathKind::OperationOutput,
                   from_utf8(receipt.location.reference).make_preferred(), Operation::Publish});
}

int WorkflowRun::perform_publish(execution::Step &current_step)
{
    const auto &step = current_step.resolved();
    const auto index = current_step.index();
    if (step.archive_publish)
    {
        return publish_editor_archive(*step.archive_publish, index);
    }

    OperatorProfile current(std::getenv(profile_environment));
    if (publication_destinations(o.file, file, current, &plan, true) != destinations)
    {
        throw std::runtime_error("The operator publication destination changed during the run");
    }

    stop_if_cancelled();
    const auto &effect = *step.publish;
    const auto &verified = publication_products.at(effect.package_step);
    if (!verified)
    {
        throw std::logic_error("Publish did not receive a verified package product");
    }

    verified->verify_content_report(stop_if_cancelled);
    const auto *archive = prepare_publication_archive(
        effect, *verified, out / (step_directory_prefix + std::to_string(effect.package_step)),
        publication_exports, stop_if_cancelled);
    if (destinations.is_http(effect.request.store))
    {
        publish_http(effect, current, index, *verified, *archive);
        return 0;
    }

    const auto publish = [&](const fs::path &destination) {
        auto provider = o.providers.directory(destination, archive);
        return artifacts::publish_verified(*provider, effect.request, *verified, stop_if_cancelled,
                                           stop_if_cancelled);
    };
    const auto receipt = [&] {
        if (!effect.credential)
        {
            const auto &store = effect.request.store;
            const auto destination = publication_directory(
                o.file, store, file.stores.at(store).path.value, destinations, resolved_publication_paths,
                [&](const auto &path) { validate_directory_store(path, installed->project); });
            return publish(destination);
        }

        if (current_host_target() != HostTarget::Windows)
        {
            throw std::invalid_argument("Explicit SMB credentials require Windows");
        }

        const auto root = from_utf8(current.get()->allowed_roots.at(effect.request.store));
        const auto &store = file.stores.at(effect.request.store);
        const auto project = fs::canonical(installed->project);
        const auto checkout = fs::canonical(o.file).parent_path();
        const auto git = fs::weakly_canonical(checkout / ".git");
        const auto worker_state = fs::weakly_canonical(checkout / state_directory);
        const auto logon = logon_smb(current, o.file, plan.workflow(), index, *effect.credential, process);
        const auto destination = artifacts::resolve_destination(o.file.parent_path(), root, store.path.value);
        if (artifacts::contains_physical_path(destination, resolved_out) ||
            artifacts::contains_physical_path(resolved_out, destination) ||
            artifacts::contains_physical_path(destination, project) ||
            (platform::fixed_local_path(git) && artifacts::contains_physical_path(git, destination)) ||
            (platform::fixed_local_path(worker_state) &&
             artifacts::contains_physical_path(worker_state, destination)))
        {
            throw std::invalid_argument("SMB destination aliases the run output, project or reserved state");
        }

        dh::validate_unreal_package_output(project, destination);
        return publish(destination);
    }();
    report_directory_publication(step.operation, effect, receipt.location, archive, publication_exports,
                                 o.report);
    return 0;
}

} // namespace dh::production
