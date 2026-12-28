#include "discovery_internals.hpp"
#include "ugs_editor.hpp"
#include <algorithm>
#include <platform_contracts/bounded_metadata.hpp>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/publication_paths.hpp>

namespace dh::unreal_detail
{
namespace fs = std::filesystem;
namespace metadata = unreal_target_metadata;
using unreal_discovery::lower_ascii;

namespace
{
constexpr auto missing_string = "Missing string in UGS target or module metadata: ";
} // namespace

namespace
{
Result<void> verify_public_certificate(const fs::path &work, const fs::path &relative)
{
    auto extension = platform::path_to_utf8(relative.extension());
    if (auto *error = extension.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (lower_ascii(std::move(*extension.value_if())) == ".pem")
    {
        auto certificates = platform::read_metadata(work / relative, "Unreal metadata");
        if (auto *error = certificates.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto &text = *certificates.value_if();
        if (text.find("-----BEGIN CERTIFICATE-----") == text.npos ||
            text.find("PRIVATE KEY-----") != text.npos)
        {
            return Result<void>::failure(
                {ErrorCode::InvalidInput, "UGS TLS runtime dependency is not a public certificate bundle"});
        }
    }

    return Result<void>::success();
}
} // namespace

Result<void> copy_runtime_file(const fs::path &root, const fs::path &work, const fs::path &stage,
                               const fs::path &relative, const std::function<Result<void>()> &checkpoint)
{
    auto checked = check_ugs_editor_path(work, work / relative);
    if (auto *error = checked.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto certificate = verify_public_certificate(work, relative);
    if (auto *error = certificate.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto original = root / relative;
    std::error_code status;
    const auto tracked = fs::exists(original, status);
    if (status)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Cannot inspect synced UGS runtime: " + status.message()});
    }

    if (tracked)
    {
        auto safe = check_ugs_editor_path(root, original);
        if (auto *error = safe.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto before = artifacts::measure(original, checkpoint);
        if (auto *error = before.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto after = artifacts::measure(work / relative, checkpoint);
        if (auto *error = after.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (*before.value_if() != *after.value_if())
        {
            return Result<void>::failure(
                {ErrorCode::InvalidState, "UGS runtime output would replace a different synced file"});
        }

        return Result<void>::success();
    }

    const auto destination = stage / relative;
    const auto exists = fs::exists(destination, status);
    if (!status && !exists)
    {
        fs::create_directories(destination.parent_path(), status);
        if (!status)
        {
            auto copied = artifacts::copy_verified_file(work / relative, destination, checkpoint);
            if (auto *error = copied.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
    }

    if (status)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Cannot stage UGS runtime product: " + status.message()});
    }

    return Result<void>::success();
}

namespace
{
Result<void> copy_content_entry(const fs::path &root, const fs::path &work, const fs::path &stage,
                                const fs::path &project_dir, const fs::directory_entry &entry,
                                std::error_code &status, const std::function<Result<void>()> &checkpoint)
{
    auto safe = check_ugs_editor_path(work, entry.path());
    if (auto *error = safe.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto relative = entry.path().lexically_relative(work);
    if (entry.is_regular_file(status))
    {
        auto allowed = ugs_editor_payload_path(relative, project_dir);
        if (auto *error = allowed.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (*allowed.value_if())
        {
            auto copied = copy_runtime_file(root, work, stage, relative, checkpoint);
            if (auto *error = copied.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
    }

    return Result<void>::success();
}
} // namespace

Result<void> collect_content(const fs::path &root, const fs::path &work, const fs::path &stage,
                             const fs::path &directory, const fs::path &project_dir,
                             const std::function<Result<void>()> &checkpoint)
{
    std::error_code status;
    if (!fs::is_directory(work / directory, status))
    {
        if (status && status != std::errc::no_such_file_or_directory)
        {
            return Result<void>::failure(
                {ErrorCode::IoFailure, "Cannot inspect UGS content: " + status.message()});
        }

        return Result<void>::success();
    }

    auto checked = check_ugs_editor_path(work, work / directory);
    if (auto *error = checked.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const fs::recursive_directory_iterator end;
    for (fs::recursive_directory_iterator entry(work / directory, status); entry != end && !status;
         entry.increment(status))
    {
        if (checkpoint)
        {
            auto ready = checkpoint();
            if (auto *error = ready.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }

        auto copied = copy_content_entry(root, work, stage, project_dir, *entry, status, checkpoint);
        if (auto *error = copied.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (status)
        {
            break;
        }
    }

    if (status)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Cannot enumerate UGS content: " + status.message()});
    }

    return Result<void>::success();
}

bool synced_editor_dependency(std::string_view extension, std::string_view path)
{
    return extension == ".uproject" || path == "engine/source/thirdparty/python3/pythonversions.txt" ||
           path == "engine/source/thirdparty/python3/pythonversions.bat" ||
           path == "engine/source/thirdparty/python3/python_versions.sh";
}

Result<fs::path> dependency_path(const metadata::Fields &fields, std::string_view name,
                                 const fs::path &project_dir)
{
    auto path = required_string(fields, name);
    if (auto *error = path.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    return receipt_relative(*path.value_if(), project_dir);
}

Result<void> stage_dependency(const fs::path &root, const fs::path &work, const fs::path &stage,
                              const fs::path &project_dir, const metadata::Fields &dependency,
                              const std::function<Result<void>()> &checkpoint)
{
    auto type = required_string(dependency, "Type");
    if (auto *error = type.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*type.value_if() == "DebugNonUFS")
    {
        return Result<void>::success();
    }

    auto resolved = dependency_path(dependency, "Path", project_dir);
    if (auto *error = resolved.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &relative = *resolved.value_if();
    auto suffix = platform::path_to_utf8(relative.extension());
    if (auto *error = suffix.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto extension = lower_ascii(std::move(*suffix.value_if()));
    constexpr std::string_view debug_extensions[]{".pdb", ".dbg", ".map", ".objpaths"};
    if (std::ranges::find(debug_extensions, extension) != std::end(debug_extensions))
    {
        return Result<void>::success();
    }

    auto name = platform::generic_path_to_utf8(relative);
    if (auto *error = name.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto path = lower_ascii(std::move(*name.value_if()));
    if (synced_editor_dependency(extension, path))
    {
        return require_binary(work, relative);
    }

    auto allowed = ugs_editor_payload_path(relative, project_dir);
    if (auto *error = allowed.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (!*allowed.value_if())
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, "Unrecognized Unreal runtime dependency for the UGS payload"});
    }

    auto copied = copy_runtime_file(root, work, stage, relative, checkpoint);
    if (auto *error = copied.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (extension == ".uplugin")
    {
        const auto content = relative.parent_path() / "Content";
        if (path == "engine/plugins/experimental/pythonscriptplugin/pythonscriptplugin.uplugin")
        {
            auto lifecycle = require_binary(work, content / "Python/_unreal_content_lifecycle.py");
            if (auto *error = lifecycle.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }

        return collect_content(root, work, stage, content, project_dir, checkpoint);
    }

    return Result<void>::success();
}

Result<void> verify_receipt_target(const metadata::Fields &receipt, std::string_view target)
{
    auto match = json::match_string_fields(
        receipt, {{"TargetName", target}, {"Platform", "Win64"}, {"Configuration", "Development"}},
        missing_string);
    if (auto *error = match.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (!*match.value_if())
    {
        return Result<void>::failure(
            {ErrorCode::InvalidState, "UGS build receipt does not match its requested target"});
    }

    return Result<void>::success();
}

namespace
{
Result<void> verify_ugs_launch(const metadata::Fields &receipt, const fs::path &stage,
                               const fs::path &project_dir, std::string_view target, std::int64_t code)
{
    auto target_match = verify_receipt_target(receipt, target);
    if (auto *error = target_match.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto version_field = field(receipt, "Version");
    if (auto *error = version_field.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto version = metadata::json_fields(*version_field.value_if());
    if (auto *error = version.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto version_match = check_version(*version.value_if(), code);
    if (auto *error = version_match.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto launch = dependency_path(receipt, "Launch", project_dir);
    if (auto *error = launch.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto binary = require_binary(stage, *launch.value_if());
    if (auto *error = binary.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::success();
}
} // namespace

Result<void> collect_runtime(const fs::path &root, const fs::path &work, const fs::path &stage,
                             const fs::path &project_dir, std::string_view target, std::int64_t code,
                             const std::function<Result<void>()> &checkpoint)
{
    auto path = receipt_path(stage, project_dir, target);
    if (auto *error = path.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    std::string receipt_text;
    auto receipt = read_fields(*path.value_if(), receipt_text);
    if (auto *error = receipt.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto launched = verify_ugs_launch(*receipt.value_if(), stage, project_dir, target, code);
    if (auto *error = launched.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto products = field(*receipt.value_if(), "BuildProducts");
    if (auto *error = products.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto parsed_products = metadata::json_objects(*products.value_if());
    if (auto *error = parsed_products.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    for (const auto &product : *parsed_products.value_if())
    {
        auto type = required_string(product, "Type");
        if (auto *error = type.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (*type.value_if() == "Executable" || *type.value_if() == "DynamicLibrary" ||
            *type.value_if() == "RequiredResource")
        {
            auto bound = dependency_path(product, "Path", project_dir);
            if (auto *error = bound.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            auto exists = require_binary(stage, *bound.value_if());
            if (auto *error = exists.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
    }

    auto dependencies = field(*receipt.value_if(), "RuntimeDependencies");
    if (auto *error = dependencies.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto parsed_dependencies = metadata::json_objects(*dependencies.value_if());
    if (auto *error = parsed_dependencies.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    for (const auto &dependency : *parsed_dependencies.value_if())
    {
        auto staged = stage_dependency(root, work, stage, project_dir, dependency, checkpoint);
        if (auto *error = staged.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    return Result<void>::success();
}

} // namespace dh::unreal_detail
