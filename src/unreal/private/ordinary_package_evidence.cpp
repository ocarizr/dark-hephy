#include "adapter_internals.hpp"
#include "target_metadata.hpp"
#include <platform_contracts/bounded_metadata.hpp>
#include <platform_contracts/paths.hpp>

namespace dh::unreal_detail
{
namespace fs = std::filesystem;

namespace
{
Result<bool> packaged_file(const fs::directory_entry &entry)
{
    std::error_code status;
    const bool file = entry.is_regular_file(status);
    if (status)
    {
        return Result<bool>::failure(
            {ErrorCode::IoFailure, "Cannot inspect Unreal package file: " + status.message()});
    }

    if (!file)
    {
        return Result<bool>::success(false);
    }

    const auto size = entry.file_size(status);
    if (status)
    {
        return Result<bool>::failure(
            {ErrorCode::IoFailure, "Cannot measure Unreal package file: " + status.message()});
    }

    return Result<bool>::success(size != 0);
}

bool matches_package_path(const fs::path &path, const fs::path &suffix)
{
    auto observed = path.end();
    auto wanted = suffix.end();
    while (wanted != suffix.begin())
    {
        if (observed == path.begin() || *--observed != *--wanted)
        {
            return false;
        }
    }

    return true;
}

Result<bool> matches_package_file(const fs::directory_entry &entry, const fs::path &directory,
                                  const fs::path &root, const fs::path &relative)
{
    if (!matches_package_path(entry.path().lexically_relative(directory), relative))
    {
        return Result<bool>::success(false);
    }

    auto found = packaged_file(entry);
    if (!found || !*found.value_if() || relative.empty())
    {
        return found;
    }

    std::error_code status;
    const auto candidate = fs::canonical(entry.path(), status);
    if (status)
    {
        return Result<bool>::failure(
            {ErrorCode::IoFailure, "Cannot resolve Unreal package file: " + status.message()});
    }

    return Result<bool>::success(artifacts::contains_path(root, candidate));
}
} // namespace

Result<bool> has_package_files(const fs::path &directory, const fs::path &relative)
{
    std::error_code status;
    if (!fs::is_directory(directory, status))
    {
        if (status && status != std::errc::no_such_file_or_directory)
        {
            return Result<bool>::failure(
                {ErrorCode::IoFailure, "Cannot inspect Unreal package output: " + status.message()});
        }

        return Result<bool>::success(false);
    }

    const auto root = relative.empty() ? directory : fs::canonical(directory, status);
    if (status)
    {
        return Result<bool>::failure(
            {ErrorCode::IoFailure, "Cannot resolve Unreal package output: " + status.message()});
    }

    const fs::recursive_directory_iterator end;
    for (fs::recursive_directory_iterator it(directory, status); it != end && !status; it.increment(status))
    {
        auto found = matches_package_file(*it, directory, root, relative);
        if (!found || *found.value_if())
        {
            return found;
        }
    }

    if (status)
    {
        return Result<bool>::failure(
            {ErrorCode::IoFailure, "Cannot enumerate Unreal package output: " + status.message()});
    }

    return Result<bool>::success(false);
}

namespace
{
Result<void> validate_named_receipt(const unreal_target_metadata::Fields &fields,
                                    const ResolvedBuild &variant, const fs::path &project,
                                    const fs::path &receipt, std::string_view platform_name,
                                    bool stock_target)
{
    namespace metadata = unreal_target_metadata;
    constexpr auto mismatch = "The package receipt does not match the qualified target";
    const auto &spec = variant.specification;
    const auto field = [&](std::string_view key) { return metadata::json_string(fields, key).value_or(""); };
    if (!variant.target || field("TargetName") != *variant.target ||
        metadata::role(field("TargetType")) != spec.role ||
        metadata::configuration(field("Configuration")) != spec.configuration ||
        field("Platform") != platform_name)
    {
        return Result<void>::failure({ErrorCode::DependencyFailure, mismatch});
    }

    auto identity = variant.identity(unreal_provider);
    if (auto *error = identity.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto architecture = build::architecture_name(identity.value_if()->architecture);
    if (auto *error = architecture.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto declared = field("Architecture");
    if (!declared.empty() && declared != *architecture.value_if())
    {
        return Result<void>::failure({ErrorCode::DependencyFailure, mismatch});
    }

    const auto receipt_project = field("Project");
    if (receipt_project.empty())
    {
        return stock_target ? Result<void>::success()
                            : Result<void>::failure({ErrorCode::DependencyFailure, mismatch});
    }

    auto decoded = platform::path_from_utf8(receipt_project);
    if (auto *error = decoded.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    std::error_code status;
    if (!fs::equivalent(receipt.parent_path() / *decoded.value_if(), project, status))
    {
        return Result<void>::failure(
            {status ? ErrorCode::IoFailure : ErrorCode::DependencyFailure, mismatch});
    }

    return Result<void>::success();
}

Result<void> verify_package_launch(const unreal_target_metadata::Fields &fields, const fs::path &project,
                                   const fs::path &binaries, const fs::path &stage, const fs::path &archive)
{
    constexpr std::string_view project_dir = "$(ProjectDir)/";
    constexpr std::string_view engine_dir = "$(EngineDir)/";
    const auto launch = unreal_target_metadata::json_string(fields, "Launch").value_or("");
    const auto folder = launch.starts_with(project_dir) ? project.stem() : fs::path("Engine");
    const auto marker = launch.starts_with(project_dir) ? project_dir : engine_dir;
    auto decoded = platform::path_from_utf8(launch.starts_with(marker) ? launch.substr(marker.size()) : "");
    if (auto *error = decoded.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &path = *decoded.value_if();
    if (path.empty() || path.has_root_path() || path != path.lexically_normal() ||
        !artifacts::contains_path(binaries, path))
    {
        return Result<void>::failure(
            {ErrorCode::DependencyFailure, "The package receipt does not identify a native launch product"});
    }

    for (const auto *root : {&stage, &archive})
    {
        auto found = has_package_files(*root, folder / path);
        if (auto *error = found.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (!*found.value_if())
        {
            return Result<void>::failure(
                {ErrorCode::DependencyFailure,
                 "The staged and archived launch products do not match the package receipt"});
        }
    }

    return Result<void>::success();
}

Result<fs::path> package_receipt_path(const UnrealTools &tools, const ResolvedBuild &variant,
                                      std::string_view platform_name, const fs::path &project,
                                      bool stock_target)
{
    if (!variant.target)
    {
        return Result<fs::path>::failure({ErrorCode::InvalidState, "The Unreal package target is missing"});
    }

    auto stem = *variant.target;
    const auto configuration = variant.specification.configuration;
    if (configuration != build::BuildConfiguration::Development)
    {
        auto label = build::configuration_label(configuration);
        if (auto *error = label.error_if())
        {
            return Result<fs::path>::failure(std::move(*error));
        }

        stem += "-" + std::string(platform_name) + "-" + std::string(*label.value_if());
    }

    auto filename = platform::path_from_utf8(stem + ".target");
    if (auto *error = filename.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    const auto relative = fs::path("Binaries") / platform_name / *filename.value_if();
    const auto project_receipt = project.parent_path() / relative;
    auto native = unreal_detail::unreal_regular_file(project_receipt);
    if (auto *error = native.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    const auto receipt_root =
        stock_target && !*native.value_if() ? tools.root / "Engine" : project.parent_path();
    const auto receipt = receipt_root / relative;
    std::error_code status;
    const auto canonical_root = fs::canonical(receipt_root, status);
    if (status)
    {
        return Result<fs::path>::failure(
            {ErrorCode::IoFailure, "Cannot resolve the Unreal package receipt root: " + status.message()});
    }

    const auto canonical_receipt = fs::canonical(receipt, status);
    if (status)
    {
        return Result<fs::path>::failure(
            {ErrorCode::IoFailure, "Cannot resolve the Unreal package receipt: " + status.message()});
    }

    if (!artifacts::contains_path(canonical_root, canonical_receipt))
    {
        return Result<fs::path>::failure(
            {ErrorCode::DependencyFailure, "The package receipt is outside its project or engine directory"});
    }

    return Result<fs::path>::success(receipt);
}

} // namespace

Result<fs::path> named_package_receipt(const UnrealTools &tools, const ResolvedBuild &variant,
                                       HostTarget host, const fs::path &project, const fs::path &stage,
                                       const fs::path &archive, bool stock_target)
{
    const auto platform_name = unreal_detail::build_platform_name(host);
    auto path = package_receipt_path(tools, variant, platform_name, project, stock_target);
    if (auto *error = path.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    const auto &receipt = *path.value_if();
    auto text = platform::read_metadata(receipt, "Unreal metadata");
    if (auto *error = text.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    auto fields = unreal_target_metadata::json_fields(*text.value_if());
    if (auto *error = fields.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    auto validated =
        validate_named_receipt(*fields.value_if(), variant, project, receipt, platform_name, stock_target);
    if (auto *error = validated.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    auto launch = verify_package_launch(*fields.value_if(), project, fs::path("Binaries") / platform_name,
                                        stage, archive);
    if (auto *error = launch.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    return path;
}

} // namespace dh::unreal_detail
