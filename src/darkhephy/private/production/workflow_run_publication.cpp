#include "production/publication_run.hpp"
#include "production/workflow_run.hpp"
#include <application/publication_metadata.hpp>
#include <application/secret_access.hpp>
#include <cstdlib>
#include <unreal/package_evidence.hpp>

namespace dh::production
{
namespace
{
Result<void> validate_http_root(const fs::path &root, const fs::path &base)
{
    constexpr auto denied = "HTTP publication requires an existing operator receiptRoot";
    if (!platform::fixed_local_path(root))
    {
        return Result<void>::failure({ErrorCode::InvalidInput, denied});
    }

    auto directory = filesystem_test(root, fs::is_directory);
    if (auto *error = directory.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (!*directory.value_if())
    {
        return Result<void>::failure({ErrorCode::InvalidInput, denied});
    }

    auto overlap = paths_overlap(base, root);
    if (auto *error = overlap.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return *overlap.value_if() ? Result<void>::failure({ErrorCode::InvalidInput, denied})
                               : Result<void>::success();
}

Result<SecretInvocation> http_secret(const OperatorProfile &profile, const WorkflowOptions &options,
                                     const ResolvedPlan &plan, size_t index, const SecretBinding &binding)
{
    auto invocation = secret_invocation(profile, options.file, plan.workflow(), index, binding);
    if (const auto *ready = invocation.value_if(); ready && ready->grant.consumer != http_secret_consumer)
    {
        return Result<SecretInvocation>::failure({ErrorCode::InvalidInput, secret_denied});
    }

    return invocation;
}
} // namespace

Result<void> WorkflowRun::validate_publications()
{
    size_t ordinal = 0;
    for (const auto &step : plan.steps())
    {
        auto validated = validate_publication(step, ++ordinal);
        if (auto *error = validated.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    return Result<void>::success();
}

Result<void> WorkflowRun::validate_publication(const ResolvedStep &step, size_t ordinal)
{
    if (step.archive_publish)
    {
        auto grant = o.providers.validate_ugs_archive(step.archive_publish->destination, out);
        if (auto *error = grant.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    if (!step.publish)
    {
        return Result<void>::success();
    }

    if (!installed)
    {
        return Result<void>::failure({ErrorCode::InvalidState, "Publication requires an installed engine"});
    }

    const auto &effect = *step.publish;
    if (destinations.is_http(effect.request.store))
    {
        if (effect.credential && !destinations.defer_destination_access)
        {
            auto invocation = http_secret(operator_profile, o, plan, ordinal, *effect.credential);
            if (auto *error = invocation.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
    }
    else
    {
        auto directory = validate_directory_publication(effect, ordinal);
        if (auto *error = directory.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    publication_products.try_emplace(effect.package_step);
    return Result<void>::success();
}

Result<void> WorkflowRun::validate_directory_publication(const PublishEffect &effect, size_t ordinal) const
{
    const auto store = destinations.directories.find(effect.request.store);
    if (store == destinations.directories.end())
    {
        return Result<void>::failure(
            {ErrorCode::InvalidState, "Missing planned artifact store: " + effect.request.store});
    }

    const auto &project = installed->project;
    if (!effect.credential)
    {
        return destinations.deferred_directory_roots.contains(effect.request.store)
                   ? Result<void>::success()
                   : validate_directory_store(store->second, project);
    }

    if (current_host_target() != HostTarget::Windows)
    {
        return Result<void>::failure({ErrorCode::InvalidInput, "Explicit SMB credentials require Windows"});
    }

    constexpr auto local_required = "Explicit SMB publication requires local project and scratch paths";
    if (!platform::fixed_local_path(resolved_out))
    {
        return Result<void>::failure({ErrorCode::InvalidInput, local_required});
    }

    auto descriptor = resolve_workflow_path(project, fs::canonical, "canonical");
    if (auto *error = descriptor.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (!platform::fixed_local_path(*descriptor.value_if()))
    {
        return Result<void>::failure({ErrorCode::InvalidInput, local_required});
    }

    auto definition = resolve_workflow_path(o.file, fs::canonical, "canonical");
    if (auto *error = definition.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (!platform::fixed_local_path(*definition.value_if()))
    {
        return Result<void>::failure({ErrorCode::InvalidInput, local_required});
    }

    if (!destinations.defer_destination_access)
    {
        auto invocation =
            secret_invocation(operator_profile, o.file, plan.workflow(), ordinal, *effect.credential);
        if (auto *error = invocation.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    return Result<void>::success();
}

Result<void> WorkflowRun::publish_http(const PublishEffect &effect, const OperatorProfile &current,
                                       size_t index, const artifacts::VerifiedProduct &verified,
                                       const artifacts::ZipExport &archive)
{
    const auto store = file.stores.find(effect.request.store);
    const auto allowed = destinations.http.find(effect.request.store);
    if (store == file.stores.end() || !store->second.http || allowed == destinations.http.end())
    {
        return Result<void>::failure({ErrorCode::InvalidState, "Missing planned HTTP publication settings"});
    }

    const auto &http = *store->second.http;
    const auto &grant = allowed->second;
    auto root = platform::path_from_utf8(grant.receipt_root);
    if (auto *error = root.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    artifacts::PublicationBearer bearer;
    if (current_host_target() == HostTarget::Windows)
    {
        if (destinations.defer_destination_access)
        {
            auto valid = validate_http_root(*root.value_if(), o.file.parent_path());
            if (auto *error = valid.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }

        if (effect.credential)
        {
            bearer = [&](const auto &use) {
                auto invocation = http_secret(current, o, plan, index, *effect.credential);
                if (auto *error = invocation.error_if())
                {
                    return Result<void>::failure(std::move(*error));
                }

                PrivateCredentialResponse response;
                auto credential = private_credential(*invocation.value_if(), effect.credential->provider,
                                                     "--http", response, process);
                if (auto *error = credential.error_if())
                {
                    return Result<void>::failure(std::move(*error));
                }

                return use(std::wstring_view(response.value.data()));
            };
        }
    }

    auto metadata = http_metadata(http.body, verified.manifest(), unreal_package_naming);
    if (auto *error = metadata.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto provider = o.providers.http(
        {http.options, std::move(*root.value_if()), std::move(*metadata.value_if()), grant.idempotency},
        archive, std::move(bearer));
    auto receipt = artifacts::publish_verified(*provider, effect.request, verified, check_stop, check_stop);
    if (auto *error = receipt.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto reference = platform::path_from_utf8(receipt.value_if()->location.reference);
    if (auto *error = reference.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return o.report.path({application::RunPathKind::OperationOutput, reference.value_if()->make_preferred(),
                          Operation::Publish});
}

Result<void> WorkflowRun::validate_smb_destination(const fs::path &destination, const fs::path &project,
                                                   const fs::path &git, const fs::path &worker_state) const
{
    constexpr auto denied = "SMB destination aliases the run output, project or reserved state";
    auto output = paths_overlap(destination, resolved_out);
    if (auto *error = output.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*output.value_if())
    {
        return Result<void>::failure({ErrorCode::InvalidInput, denied});
    }

    auto descriptor = artifacts::contains_physical_path(destination, project);
    if (auto *error = descriptor.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*descriptor.value_if())
    {
        return Result<void>::failure({ErrorCode::InvalidInput, denied});
    }

    for (const auto &path : {git, worker_state})
    {
        if (platform::fixed_local_path(path))
        {
            auto inside = artifacts::contains_physical_path(path, destination);
            if (auto *error = inside.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            if (*inside.value_if())
            {
                return Result<void>::failure({ErrorCode::InvalidInput, denied});
            }
        }
    }

    return validate_unreal_package_output(project, destination);
}

Result<artifacts::Receipt> WorkflowRun::publish_directory(const PublishEffect &effect,
                                                          const StoreResource &store,
                                                          OperatorProfile &profile, size_t index,
                                                          const artifacts::VerifiedProduct &verified,
                                                          const artifacts::ZipExport *archive)
{
    const auto publish = [&](const fs::path &destination) {
        auto provider = o.providers.directory(destination, archive);
        return artifacts::publish_verified(*provider, effect.request, verified, check_stop, check_stop);
    };
    if (!effect.credential)
    {
        auto resolved = publication_directory(
            o.file, effect.request.store, store.path.value, destinations, resolved_publication_paths,
            [&](const auto &path) { return validate_directory_store(path, installed->project); });
        if (auto *error = resolved.error_if())
        {
            return Result<artifacts::Receipt>::failure(std::move(*error));
        }

        return publish(*resolved.value_if());
    }

    return publish_smb(effect, store, profile, index, publish);
}

Result<artifacts::Receipt> WorkflowRun::publish_smb(
    const PublishEffect &effect, const StoreResource &store, OperatorProfile &profile, size_t index,
    const std::function<Result<artifacts::Receipt>(const fs::path &)> &publish)
{
    if (current_host_target() != HostTarget::Windows)
    {
        return Result<artifacts::Receipt>::failure(
            {ErrorCode::InvalidInput, "Explicit SMB credentials require Windows"});
    }

    // Use the allowed share root for physical verification under the isolated logon.
    auto loaded = profile.get();
    if (auto *error = loaded.error_if())
    {
        return Result<artifacts::Receipt>::failure(std::move(*error));
    }

    const auto &current = *loaded.value_if();
    if (!current)
    {
        return Result<artifacts::Receipt>::failure({ErrorCode::InvalidInput, secret_denied});
    }

    const auto allowed = current->allowed_roots.find(effect.request.store);
    if (allowed == current->allowed_roots.end())
    {
        return Result<artifacts::Receipt>::failure({ErrorCode::InvalidInput, secret_denied});
    }

    auto root = platform::path_from_utf8(allowed->second);
    if (auto *error = root.error_if())
    {
        return Result<artifacts::Receipt>::failure(std::move(*error));
    }

    auto project = resolve_workflow_path(installed->project, fs::canonical, "canonical");
    if (auto *error = project.error_if())
    {
        return Result<artifacts::Receipt>::failure(std::move(*error));
    }

    auto definition = resolve_workflow_path(o.file, fs::canonical, "canonical");
    if (auto *error = definition.error_if())
    {
        return Result<artifacts::Receipt>::failure(std::move(*error));
    }

    const auto checkout = definition.value_if()->parent_path();
    auto git = resolve_workflow_path(checkout / ".git", fs::weakly_canonical, "weakly_canonical");
    if (auto *error = git.error_if())
    {
        return Result<artifacts::Receipt>::failure(std::move(*error));
    }

    auto state = resolve_workflow_path(checkout / state_directory, fs::weakly_canonical, "weakly_canonical");
    if (auto *error = state.error_if())
    {
        return Result<artifacts::Receipt>::failure(std::move(*error));
    }

    auto logon = logon_smb(profile, o.file, plan.workflow(), index, *effect.credential, process);
    if (auto *error = logon.error_if())
    {
        return Result<artifacts::Receipt>::failure(std::move(*error));
    }

    auto destination =
        artifacts::resolve_destination(o.file.parent_path(), *root.value_if(), store.path.value);
    if (auto *error = destination.error_if())
    {
        return Result<artifacts::Receipt>::failure(std::move(*error));
    }

    auto valid = validate_smb_destination(*destination.value_if(), *project.value_if(), *git.value_if(),
                                          *state.value_if());
    if (auto *error = valid.error_if())
    {
        return Result<artifacts::Receipt>::failure(std::move(*error));
    }

    return publish(*destination.value_if());
}

Result<int> WorkflowRun::perform_publish(execution::Step &current_step)
{
    const auto &step = current_step.resolved();
    const auto index = current_step.index();
    if (step.archive_publish)
    {
        return publish_editor_archive(*step.archive_publish, index);
    }

    OperatorProfile current(std::getenv(profile_environment));
    auto authorized = publication_destinations(o.file, file, current, &plan, true);
    if (auto *error = authorized.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    if (*authorized.value_if() != destinations)
    {
        return Result<int>::failure(
            {ErrorCode::InvalidState, "The operator publication destination changed during the run"});
    }

    auto active = check_stop();
    if (auto *error = active.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    const auto &effect = *step.publish;
    const auto producer = publication_products.find(effect.package_step);
    if (producer == publication_products.end() || !producer->second)
    {
        return Result<int>::failure(
            {ErrorCode::InvalidState, "Publish did not receive a verified package product"});
    }

    const auto &verified = *producer->second;
    auto content = verified.verify_content_report(check_stop);
    if (auto *error = content.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    auto exported = prepare_publication_archive(
        effect, verified, out / (step_directory_prefix + std::to_string(effect.package_step)),
        publication_exports, check_stop);
    if (auto *error = exported.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    const auto *archive = *exported.value_if();
    if (destinations.is_http(effect.request.store))
    {
        if (!archive)
        {
            return Result<int>::failure(
                {ErrorCode::InvalidState, "HTTP publication requires a verified archive"});
        }

        auto published = publish_http(effect, current, index, verified, *archive);
        if (auto *error = published.error_if())
        {
            return Result<int>::failure(std::move(*error));
        }

        return Result<int>::success(0);
    }

    const auto store = file.stores.find(effect.request.store);
    if (store == file.stores.end())
    {
        return Result<int>::failure(
            {ErrorCode::InvalidState, "Missing planned artifact store: " + effect.request.store});
    }

    auto receipt = publish_directory(effect, store->second, current, index, verified, archive);
    if (auto *error = receipt.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    auto reported = report_directory_publication(step.operation, effect, receipt.value_if()->location,
                                                 archive, publication_exports, o.report);
    if (auto *error = reported.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    return Result<int>::success(0);
}
} // namespace dh::production
