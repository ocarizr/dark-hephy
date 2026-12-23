#include "adapter_internals.hpp"
#include "discovery_internals.hpp"
#include "target_metadata.hpp"
#include <fstream>
#include <platform_contracts/legacy/paths.hpp>
#include <result/throwing_boundary.hpp>
#include <stdexcept>

namespace fs = std::filesystem;

namespace dh
{
using unreal_detail::utf8;

namespace
{
constexpr auto package_report_filename = "package-result.json";
constexpr auto package_log_filename = "uat.stdout.log";
constexpr auto package_stage_directory = "stage";
constexpr auto package_archive_directory = "archive";
constexpr auto uat_saved_directory = "uat-saved";
constexpr auto uat_logs_directory = "uat-logs";

bool has_package_files(const fs::path &directory)
{
    if (fs::is_directory(directory))
    {
        for (const auto &entry : fs::recursive_directory_iterator(directory))
        {
            if (entry.is_regular_file() && entry.file_size() > 0)
            {
                return true;
            }
        }
    }

    return false;
}

void validate_named_receipt(const unreal_target_metadata::Fields &fields, const ResolvedBuild &variant,
                            const fs::path &project, const fs::path &receipt, std::string_view platform,
                            bool stock_target)
{
    namespace metadata = unreal_target_metadata;
    const auto &spec = variant.specification;
    const auto field = [&](std::string_view key) { return metadata::json_string(fields, key).value_or(""); };
    const auto identity = dh::legacy::value_or_throw(variant.identity(unreal_provider));
    const auto architecture = field("Architecture");
    const auto receipt_project = field("Project");
    if (field("TargetName") != *variant.target || metadata::role(field("TargetType")) != spec.role ||
        metadata::configuration(field("Configuration")) != spec.configuration ||
        field("Platform") != platform ||
        (!architecture.empty() &&
         architecture != dh::legacy::value_or_throw(build::architecture_name(identity.architecture))) ||
        (receipt_project.empty()
             ? !stock_target
             : !fs::equivalent(receipt.parent_path() / from_utf8(receipt_project), project)))
    {
        throw std::runtime_error("The package receipt does not match the qualified target");
    }
}

fs::path named_package_receipt(const UnrealTools &tools, const ResolvedBuild &variant, HostTarget host,
                               const fs::path &project, const fs::path &stage, const fs::path &archive,
                               bool stock_target)
{
    namespace metadata = unreal_target_metadata;
    const auto &spec = variant.specification;
    const auto platform = unreal_detail::build_platform_name(host);
    auto stem = *variant.target;
    if (spec.configuration != build::BuildConfiguration::Development)
    {
        stem += "-" + std::string(platform) + "-" +
                std::string(dh::legacy::value_or_throw(build::configuration_label(spec.configuration)));
    }

    const auto binaries = fs::path("Binaries") / platform;
    const auto filename = stem + ".target";
    const auto project_receipt = project.parent_path() / binaries / filename;
    const auto receipt_root =
        stock_target && !fs::is_regular_file(project_receipt) ? tools.root / "Engine" : project.parent_path();
    const auto receipt = receipt_root / binaries / filename;
    if (!artifacts::contains_path(fs::canonical(receipt_root), fs::canonical(receipt)))
    {
        throw std::runtime_error("The package receipt is outside its project or engine directory");
    }

    const auto text = metadata::read(receipt);
    const auto fields = dh::legacy::metadata_or_throw(metadata::json_fields(text));
    const auto field = [&](std::string_view key) { return metadata::json_string(fields, key).value_or(""); };
    validate_named_receipt(fields, variant, project, receipt, platform, stock_target);

    constexpr std::string_view project_dir = "$(ProjectDir)/";
    constexpr std::string_view engine_dir = "$(EngineDir)/";
    const auto launch = field("Launch");
    const auto folder = launch.starts_with(project_dir) ? project.stem() : fs::path("Engine");
    const auto marker = launch.starts_with(project_dir) ? project_dir : engine_dir;
    const auto launch_path =
        launch.starts_with(marker) ? from_utf8(launch.substr(marker.size())) : fs::path{};
    if (launch_path.empty() || launch_path.has_root_path() || launch_path != launch_path.lexically_normal() ||
        !artifacts::contains_path(binaries, launch_path))
    {
        throw std::runtime_error("The package receipt does not identify a native launch product");
    }

    const auto relative = (folder / launch_path).generic_u8string();
    const auto suffix = u8"/" + relative;
    const auto has_launch = [&](const fs::path &root) {
        const auto canonical = fs::canonical(root);
        return std::ranges::any_of(fs::recursive_directory_iterator(root), [&](const auto &entry) {
            const auto path = entry.path().lexically_relative(root).generic_u8string();
            return (path == relative || path.ends_with(suffix)) && entry.is_regular_file() &&
                   artifacts::contains_path(canonical, fs::canonical(entry.path())) && entry.file_size() != 0;
        });
    };
    if (!has_launch(stage) || !has_launch(archive))
    {
        throw std::runtime_error("The staged and archived launch products do not match the package receipt");
    }

    return receipt;
}

std::vector<std::string> package_invocation_arguments(const UnrealTools &tools, const ResolvedBuild &variant,
                                                      HostTarget host, const fs::path &project,
                                                      const fs::path &output)
{
    auto args = unreal_detail::package_variant_arguments(
        variant, host, project, output / package_stage_directory, output / package_archive_directory);
    const auto saved = output / uat_saved_directory;
    const auto logs = output / uat_logs_directory;
    unreal_detail::prefix_uat_arguments(tools, saved, logs, args);
    return args;
}

void write_package_report(const fs::path &output, const UnrealTools &tools, const ResolvedBuild &variant,
                          const ResolvedPackageOptions &options, HostTarget host,
                          const std::vector<std::string> &args, std::string_view outcome,
                          std::optional<int> exit_code, const fs::path &receipt,
                          std::string_view evidence_error)
{
    using artifacts::json_string;
    std::ofstream file(output / package_report_filename, std::ios::binary);
    file.exceptions(std::ios::badbit | std::ios::failbit);
    const auto &spec = variant.specification;
    file << "{\"target\":" << json_string(*variant.target)
         << ",\"role\":" << json_string(dh::legacy::value_or_throw(build::role_name(spec.role)))
         << ",\"configuration\":"
         << json_string(dh::legacy::value_or_throw(build::configuration_name(spec.configuration)))
         << ",\"platform\":" << json_string(dh::legacy::value_or_throw(build::platform_name(spec.platform)))
         << ",\"native_platform\":" << json_string(unreal_detail::build_platform_name(host))
         << ",\"identity\":"
         << artifacts::identity_json(dh::legacy::value_or_throw(variant.identity(unreal_provider)))
         << ",\"stage\":" << json_string(package_stage_directory)
         << ",\"archive\":" << json_string(package_archive_directory)
         << ",\"outcome\":" << json_string(outcome);
    if (options.name)
    {
        file << ",\"name\":" << json_string(*options.name);
    }

    if (exit_code)
    {
        file << ",\"exit_code\":" << *exit_code;
    }

    if (!receipt.empty())
    {
        file << ",\"source_receipt\":" << json_string(utf8(receipt));
    }

    if (!evidence_error.empty())
    {
        file << ",\"reason\":" << json_string(evidence_error);
    }

    file << ",\"command\":[" << json_string(utf8(tools.dotnet));
    for (const auto &arg : args)
    {
        file << ',' << json_string(arg);
    }

    file << "]}\n";
    file.close();
}

engine::CompletedOperation package_variant(const UnrealTools &tools, const ResolvedBuild &variant,
                                           const ResolvedPackageOptions &options, HostTarget host,
                                           const fs::path &project, const fs::path &output,
                                           const UnrealProcessContext &process)
{
    const bool stock_target = variant.specification.target && unreal_discovery::project_descriptor_kind(
                                                                  project) == UnrealProjectKind::ContentOnly;
    const auto stage = output / package_stage_directory;
    const auto archive = output / package_archive_directory;
    const auto saved = output / uat_saved_directory;
    const auto logs = output / uat_logs_directory;
    const auto args = package_invocation_arguments(tools, variant, host, project, output);
    validate_unreal_package_output(project, output);
    if (!fs::create_directory(output))
    {
        throw std::runtime_error("Package directory already exists: " + utf8(output));
    }

    fs::create_directory(saved);
    fs::create_directory(logs);
    std::optional<int> exit_code;
    std::string_view outcome = "error";
    fs::path receipt;
    std::string evidence_error;
    bool complete = false;
    try
    {
        exit_code = unreal_detail::launch(tools.dotnet, args, process, output / package_log_filename);
        if (process.cancelled && process.cancelled())
        {
            throw std::runtime_error("Run cancelled");
        }

        if (*exit_code == 0 && variant.specification.target)
        {
            try
            {
                receipt = named_package_receipt(tools, variant, host, project, stage, archive, stock_target);
            }
            catch (const std::runtime_error &error)
            {
                evidence_error = error.what();
            }

            complete = !receipt.empty();
        }
        else
        {
            complete = *exit_code == 0 && has_package_files(stage) && has_package_files(archive);
        }

        outcome = complete ? "succeeded" : *exit_code == 0 ? "evidence_unavailable" : "failed";
    }
    catch (...)
    {
        if (process.cancelled && process.cancelled())
        {
            outcome = "cancelled";
        }

        write_package_report(output, tools, variant, options, host, args, outcome, exit_code, receipt,
                             evidence_error);
        throw;
    }

    write_package_report(output, tools, variant, options, host, args, outcome, exit_code, receipt,
                         evidence_error);
    return {*exit_code, engine::package_evidence(complete, archive, false), evidence_error};
}
} // namespace

void unreal_detail::check_package_variant(const build::BuildSpecification &spec,
                                          const ResolvedPackageOptions &options)
{
    using namespace build;
    if (spec.configuration != BuildConfiguration::Development &&
        spec.configuration != BuildConfiguration::Shipping &&
        spec.configuration != BuildConfiguration::DebugGame)
    {
        throw std::invalid_argument(
            "Unreal packaging does not support " +
            std::string(dh::legacy::value_or_throw(configuration_name(spec.configuration))) +
            " configuration");
    }

    if ((!options.scenes.empty() || options.boot || options.strict.value_or(false)) &&
        (spec.role != BuildRole::Game || spec.platform != TargetPlatform::Windows))
    {
        throw std::invalid_argument(
            "Unreal selected-scene, boot and strict packaging require the Game role on Win64");
    }

    if (options.container && options.scenes.empty())
    {
        throw std::invalid_argument("Unreal package container selection requires explicit scenes");
    }

    if (options.boot && spec.configuration == BuildConfiguration::Shipping)
    {
        throw std::invalid_argument(
            "Unreal Shipping boot verification is unsupported because it requires runtime logging");
    }
}

engine::CompletedOperation unreal_detail::run_package_variant(
    const UnrealTools &tools, const ResolvedBuild &variant, const ResolvedPackageOptions &options,
    HostTarget host, const fs::path &project, const fs::path &output, const UnrealProcessContext &process)
{
    return package_variant(tools, variant, options, host, project, output, process);
}

engine::CompletedOperation unreal_detail::legacy_package_result(int exit_code,
                                                                const engine::LowerRequest &request)
{
    const auto &output = request.output;
    const auto target = request.host;
    const auto &step = request.bound;
    const bool succeeded = exit_code == 0 && has_package_files(output);
    if (step.package.name && fs::is_directory(output))
    {
        using artifacts::json_string;
        const auto report = output / package_report_filename;
        if (fs::exists(fs::symlink_status(report)))
        {
            throw std::runtime_error("Package output collides with package-result.json");
        }

        std::ofstream file(report, std::ios::binary);
        file.exceptions(std::ios::badbit | std::ios::failbit);
        const ResolvedBuild legacy{
            dh::legacy::value_or_throw(build::resolve(build::BuildOperation::Package, {}, target))};
        file << "{\"name\":" << json_string(*step.package.name) << ",\"identity\":"
             << artifacts::identity_json(dh::legacy::value_or_throw(legacy.identity(unreal_provider)))
             << ",\"archive\":\".\",\"outcome\":" << json_string(succeeded ? "succeeded" : "failed")
             << ",\"exit_code\":" << exit_code << "}\n";
        file.close();
    }

    engine::CompletedOperation completed{exit_code};
    if (succeeded)
    {
        completed.product = engine::PackageEvidence{output, false};
    }

    return completed;
}
} // namespace dh
