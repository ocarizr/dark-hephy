#include "adapter_internals.hpp"
#include "discovery_internals.hpp"
#include <platform_contracts/paths.hpp>
#include <sstream>

namespace fs = std::filesystem;

namespace dh
{
namespace
{
using unreal_detail::has_package_files;
using unreal_detail::named_package_receipt;

constexpr auto package_report_filename = "package-result.json";
constexpr auto package_log_filename = "uat.stdout.log";
constexpr auto package_stage_directory = "stage";
constexpr auto package_archive_directory = "archive";
constexpr auto uat_saved_directory = "uat-saved";
constexpr auto uat_logs_directory = "uat-logs";

Result<std::vector<std::string>> package_invocation_arguments(const UnrealTools &tools,
                                                              const ResolvedBuild &variant, HostTarget host,
                                                              const fs::path &project, const fs::path &output)
{
    auto arguments = unreal_detail::package_variant_arguments(
        variant, host, project, output / package_stage_directory, output / package_archive_directory);
    if (!arguments)
    {
        return arguments;
    }

    auto prefix = unreal_detail::prefix_uat_arguments(tools, output / uat_saved_directory,
                                                      output / uat_logs_directory, *arguments.value_if());
    if (auto *error = prefix.error_if())
    {
        return Result<std::vector<std::string>>::failure(std::move(*error));
    }

    return arguments;
}

struct PackageRun
{
    std::optional<int> exit_code{};
    std::string_view outcome = "error";
    fs::path receipt{};
    std::string evidence_error{};
    bool complete = false;
};

Result<void> write_package_identity(std::ostream &report, const ResolvedBuild &variant, HostTarget host)
{
    using artifacts::json_string;
    if (!variant.target)
    {
        return Result<void>::failure({ErrorCode::InvalidState, "The Unreal package target is missing"});
    }

    const auto &spec = variant.specification;
    auto role = build::role_name(spec.role);
    auto configuration = build::configuration_name(spec.configuration);
    auto platform_name = build::platform_name(spec.platform);
    for (auto *field : {&role, &configuration, &platform_name})
    {
        if (auto *error = field->error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    auto identity = variant.identity(unreal_provider);
    if (auto *error = identity.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto identity_text = artifacts::identity_json(*identity.value_if());
    if (auto *error = identity_text.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    report << "{\"target\":" << json_string(*variant.target) << ",\"role\":" << json_string(*role.value_if())
           << ",\"configuration\":" << json_string(*configuration.value_if())
           << ",\"platform\":" << json_string(*platform_name.value_if())
           << ",\"native_platform\":" << json_string(unreal_detail::build_platform_name(host))
           << ",\"identity\":" << *identity_text.value_if();
    return Result<void>::success();
}

Result<void> write_package_report(const fs::path &output, const UnrealTools &tools,
                                  const ResolvedBuild &variant, const ResolvedPackageOptions &options,
                                  HostTarget host, const std::vector<std::string> &args,
                                  const PackageRun &run)
{
    using artifacts::json_string;
    std::ostringstream report;
    auto identity = write_package_identity(report, variant, host);
    if (!identity)
    {
        return identity;
    }

    report << ",\"stage\":" << json_string(package_stage_directory)
           << ",\"archive\":" << json_string(package_archive_directory)
           << ",\"outcome\":" << json_string(run.outcome);
    if (options.name)
    {
        report << ",\"name\":" << json_string(*options.name);
    }

    if (run.exit_code)
    {
        report << ",\"exit_code\":" << *run.exit_code;
    }

    if (!run.receipt.empty())
    {
        auto path = platform::path_to_utf8(run.receipt);
        if (auto *error = path.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        report << ",\"source_receipt\":" << json_string(*path.value_if());
    }

    if (!run.evidence_error.empty())
    {
        report << ",\"reason\":" << json_string(run.evidence_error);
    }

    auto dotnet = platform::path_to_utf8(tools.dotnet);
    if (auto *error = dotnet.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    report << ",\"command\":[" << json_string(*dotnet.value_if());
    for (const auto &arg : args)
    {
        report << ',' << json_string(arg);
    }

    report << "]}\n";
    return unreal_detail::write_evidence(output / package_report_filename, report.str());
}

Result<void> prepare_package_output(const fs::path &project, const fs::path &output)
{
    auto safe = validate_unreal_package_output(project, output);
    if (!safe)
    {
        return safe;
    }

    std::error_code status;
    if (!fs::create_directory(output, status))
    {
        auto name = platform::path_to_utf8(output);
        return Result<void>::failure(
            {ErrorCode::IoFailure, status ? "Cannot create Unreal package directory: " + status.message()
                                          : "Package directory already exists: " +
                                                (name ? *name.value_if() : std::string("output"))});
    }

    for (const auto *folder : {uat_saved_directory, uat_logs_directory})
    {
        fs::create_directory(output / folder, status);
        if (status)
        {
            return Result<void>::failure(
                {ErrorCode::IoFailure, "Cannot create Unreal UAT output: " + status.message()});
        }
    }

    return Result<void>::success();
}

Result<void> inspect_package_run(PackageRun &run, const UnrealTools &tools, const ResolvedBuild &variant,
                                 HostTarget host, const fs::path &project, const fs::path &output)
{
    if (run.exit_code != 0)
    {
        run.outcome = "failed";
        return Result<void>::success();
    }

    const auto stage = output / package_stage_directory;
    const auto archive = output / package_archive_directory;
    if (variant.specification.target)
    {
        const bool stock_target =
            unreal_discovery::project_descriptor_kind(project) == UnrealProjectKind::ContentOnly;
        auto receipt = named_package_receipt(tools, variant, host, project, stage, archive, stock_target);
        if (auto *error = receipt.error_if())
        {
            run.evidence_error = std::move(error->message);
        }
        else
        {
            run.receipt = std::move(*receipt.value_if());
            run.complete = true;
        }
    }
    else
    {
        auto staged = has_package_files(stage);
        if (auto *error = staged.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (*staged.value_if())
        {
            auto archived = has_package_files(archive);
            if (auto *error = archived.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            run.complete = *archived.value_if();
        }
    }

    run.outcome = run.complete ? "succeeded" : "evidence_unavailable";
    return Result<void>::success();
}

Result<void> run_package_tool(PackageRun &run, const UnrealTools &tools, const ResolvedBuild &variant,
                              HostTarget host, const fs::path &project, const fs::path &output,
                              const std::vector<std::string> &args, const UnrealProcessContext &process)
{
    auto launched = unreal_detail::launch(tools.dotnet, args, process, output / package_log_filename);
    if (launched)
    {
        run.exit_code = *launched.value_if();
    }

    if (process.cancelled && process.cancelled())
    {
        run.outcome = "cancelled";
        return Result<void>::failure({ErrorCode::Cancelled, "Run cancelled"});
    }

    if (auto *error = launched.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return inspect_package_run(run, tools, variant, host, project, output);
}

Result<void> write_default_package_report(const engine::LowerRequest &request, int exit_code, bool succeeded)
{
    const auto &output = request.output;
    std::error_code status;
    if (!request.bound.package.name || !fs::is_directory(output, status))
    {
        if (status && status != std::errc::no_such_file_or_directory)
        {
            return Result<void>::failure(
                {ErrorCode::IoFailure,
                 "Cannot inspect Unreal package report directory: " + status.message()});
        }

        return Result<void>::success();
    }

    const auto report_path = output / package_report_filename;
    if (fs::exists(fs::symlink_status(report_path, status)))
    {
        return Result<void>::failure(
            {ErrorCode::DependencyFailure, "Package output collides with package-result.json"});
    }

    if (status && status != std::errc::no_such_file_or_directory)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Cannot inspect package-result.json: " + status.message()});
    }

    auto spec = build::resolve(build::BuildOperation::Package, {}, request.host);
    if (auto *error = spec.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const ResolvedBuild legacy{std::move(*spec.value_if())};
    auto identity = legacy.identity(unreal_provider);
    if (auto *error = identity.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto identity_text = artifacts::identity_json(*identity.value_if());
    if (auto *error = identity_text.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    using artifacts::json_string;
    std::ostringstream report;
    report << "{\"name\":" << json_string(*request.bound.package.name)
           << ",\"identity\":" << *identity_text.value_if()
           << ",\"archive\":\".\",\"outcome\":" << json_string(succeeded ? "succeeded" : "failed")
           << ",\"exit_code\":" << exit_code << "}\n";
    return unreal_detail::write_evidence(report_path, report.str());
}
} // namespace

Result<void> unreal_detail::check_package_variant(const build::BuildSpecification &spec,
                                                  const ResolvedPackageOptions &options)
{
    using namespace build;
    if (spec.configuration != BuildConfiguration::Development &&
        spec.configuration != BuildConfiguration::Shipping &&
        spec.configuration != BuildConfiguration::DebugGame)
    {
        auto configuration = configuration_name(spec.configuration);
        if (auto *error = configuration.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        return Result<void>::failure({ErrorCode::InvalidInput, "Unreal packaging does not support " +
                                                                   std::string(*configuration.value_if()) +
                                                                   " configuration"});
    }

    if ((!options.scenes.empty() || options.boot || options.strict.value_or(false)) &&
        (spec.role != BuildRole::Game || spec.platform != TargetPlatform::Windows))
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput,
             "Unreal selected-scene, boot and strict packaging require the Game role on Win64"});
    }

    if (options.container && options.scenes.empty())
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, "Unreal package container selection requires explicit scenes"});
    }

    if (options.boot && spec.configuration == BuildConfiguration::Shipping)
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput,
             "Unreal Shipping boot verification is unsupported because it requires runtime logging"});
    }

    return Result<void>::success();
}

Result<engine::CompletedOperation> unreal_detail::run_package_variant(
    const UnrealTools &tools, const ResolvedBuild &variant, const ResolvedPackageOptions &options,
    HostTarget host, const fs::path &project, const fs::path &output, const UnrealProcessContext &process)
{
    auto args = package_invocation_arguments(tools, variant, host, project, output);
    if (auto *error = args.error_if())
    {
        return Result<engine::CompletedOperation>::failure(std::move(*error));
    }

    auto prepared = prepare_package_output(project, output);
    if (auto *error = prepared.error_if())
    {
        return Result<engine::CompletedOperation>::failure(std::move(*error));
    }

    PackageRun run;
    auto result = run_package_tool(run, tools, variant, host, project, output, *args.value_if(), process);
    auto reported = write_package_report(output, tools, variant, options, host, *args.value_if(), run);
    if (auto *error = reported.error_if())
    {
        return Result<engine::CompletedOperation>::failure(std::move(*error));
    }

    if (auto *error = result.error_if())
    {
        return Result<engine::CompletedOperation>::failure(std::move(*error));
    }

    return Result<engine::CompletedOperation>::success(engine::CompletedOperation{
        run.exit_code.value_or(1),
        engine::package_evidence(run.complete, output / package_archive_directory, false),
        std::move(run.evidence_error)});
}

Result<engine::CompletedOperation> unreal_detail::legacy_package_result(int exit_code,
                                                                        const engine::LowerRequest &request)
{
    bool succeeded = false;
    if (exit_code == 0)
    {
        auto packaged = has_package_files(request.output);
        if (auto *error = packaged.error_if())
        {
            return Result<engine::CompletedOperation>::failure(std::move(*error));
        }

        succeeded = *packaged.value_if();
    }

    auto reported = write_default_package_report(request, exit_code, succeeded);
    if (auto *error = reported.error_if())
    {
        return Result<engine::CompletedOperation>::failure(std::move(*error));
    }

    return Result<engine::CompletedOperation>::success(
        engine::CompletedOperation{exit_code, engine::package_evidence(succeeded, request.output, false)});
}
} // namespace dh
