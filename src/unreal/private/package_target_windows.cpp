#include "selected_package.hpp"
#include "target_metadata.hpp"
#include <platform_contracts/bounded_metadata.hpp>
#include <platform_contracts/paths.hpp>

namespace dh::unreal_detail
{
namespace metadata = unreal_target_metadata;
using unreal_discovery::supports_io_store;

namespace
{
Result<bool> matches_staged_binary(const metadata::Fields &fields, std::string_view architecture,
                                   const build::Identity &identity, const SelectedPackageBuild &build,
                                   const fs::path &receipt, const fs::path &executable,
                                   const artifacts::FileInventory::mapped_type &evidence)
{
    auto qualified = dh::qualified_unreal_identity(build.build);
    if (auto *error = qualified.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto &engine_identity = *qualified.value_if();
    const auto version = fields.find("Version");
    if (version == fields.end())
    {
        return Result<bool>::success(false);
    }

    auto parsed = metadata::json_fields(version->second);
    if (auto *error = parsed.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto &observed = *parsed.value_if();
    const auto equals = [&](std::string_view key, unsigned number) {
        const auto found = observed.find(key);
        return found != observed.end() && found->second == std::to_string(number);
    };
    const auto build_id = metadata::json_string(observed, "BuildId");
    const auto binary = receipt.parent_path() / executable.filename();
    auto architecture_name = dh::build::architecture_name(identity.architecture);
    if (auto *error = architecture_name.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    std::error_code status;
    if (architecture != *architecture_name.value_if() ||
        !equals("MajorVersion", engine_identity.version.major) ||
        !equals("MinorVersion", engine_identity.version.minor) ||
        !equals("PatchVersion", engine_identity.version.patch) ||
        !equals("Changelist", engine_identity.changelist) ||
        (!engine_identity.build_id.empty() && build_id != engine_identity.build_id) ||
        !fs::is_regular_file(binary, status))
    {
        return Result<bool>::success(false);
    }

    auto plain = require_plain_path(binary);
    if (auto *error = plain.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    auto measured = artifacts::measure(binary);
    if (auto *error = measured.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    return Result<bool>::success(*measured.value_if() == evidence);
}

Result<bool> matches_staged_launch(const metadata::Fields &fields, bool engine_launch,
                                   const fs::path &receipt, const fs::path &project,
                                   const fs::path &executable)
{
    const auto field = [&](std::string_view key) { return metadata::json_string(fields, key).value_or(""); };
    const auto launch_marker = engine_launch ? "$(EngineDir)/" : "$(ProjectDir)/";
    auto name = platform::path_to_utf8(executable.filename());
    if (auto *error = name.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto launch = std::string(launch_marker) + "Binaries/Win64/" + *name.value_if();
    if (field("Launch") != launch)
    {
        return Result<bool>::success(false);
    }

    const auto receipt_project = field("Project");
    if (receipt_project.empty())
    {
        return Result<bool>::success(engine_launch);
    }

    auto path = platform::path_from_utf8(receipt_project);
    if (auto *error = path.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    std::error_code status;
    const auto matches = fs::equivalent(receipt.parent_path() / *path.value_if(), project, status);
    if (status)
    {
        return Result<bool>::failure(
            {ErrorCode::IoFailure, "Cannot inspect staged receipt project: " + status.message()});
    }

    return Result<bool>::success(matches);
}

struct StagedCandidate
{
    std::string target;
    fs::path executable;
};

Result<std::optional<StagedCandidate>> staged_candidate(std::string_view name, std::uintmax_t bytes,
                                                        const fs::path &project_stage,
                                                        const fs::path &engine_stage, std::string_view suffix)
{
    auto decoded = platform::path_from_utf8(name);
    if (auto *error = decoded.error_if())
    {
        return Result<std::optional<StagedCandidate>>::failure(std::move(*error));
    }

    const auto &executable = *decoded.value_if();
    const auto parent = executable.parent_path();
    if (bytes == 0 || executable.extension() != ".exe" || (parent != project_stage && parent != engine_stage))
    {
        return Result<std::optional<StagedCandidate>>::success(std::nullopt);
    }

    auto encoded = platform::path_to_utf8(executable.stem());
    if (auto *error = encoded.error_if())
    {
        return Result<std::optional<StagedCandidate>>::failure(std::move(*error));
    }

    auto &target = *encoded.value_if();
    if (!target.ends_with(suffix))
    {
        return Result<std::optional<StagedCandidate>>::success(std::nullopt);
    }

    target.resize(target.size() - suffix.size());
    if (target.empty() || (parent == engine_stage && target != stock_game_target))
    {
        return Result<std::optional<StagedCandidate>>::success(std::nullopt);
    }

    return Result<std::optional<StagedCandidate>>::success(StagedCandidate{std::move(target), executable});
}

Result<fs::path> staged_receipt_path(const std::string &target, std::string_view suffix,
                                     const fs::path &project_binaries, const fs::path &engine_binaries)
{
    auto receipt_name = platform::path_from_utf8(target + std::string(suffix) + ".target");
    if (auto *error = receipt_name.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    auto receipt = project_binaries / *receipt_name.value_if();
    std::error_code status;
    if (!fs::is_regular_file(receipt, status) && target == stock_game_target &&
        (!status || status == std::errc::no_such_file_or_directory))
    {
        receipt = engine_binaries / *receipt_name.value_if();
    }

    if (!fs::is_regular_file(receipt, status))
    {
        if (status && status != std::errc::no_such_file_or_directory)
        {
            return Result<fs::path>::failure(
                {ErrorCode::IoFailure, "Cannot inspect staged target receipt: " + status.message()});
        }

        return Result<fs::path>::success();
    }

    return Result<fs::path>::success(std::move(receipt));
}

Result<bool> matches_receipt_identity(const metadata::Fields &fields, std::string_view target,
                                      std::string_view architecture, const build::Identity &identity)
{
    const auto field = [&](std::string_view key) { return metadata::json_string(fields, key).value_or(""); };
    if (field("TargetName") != target || field("Platform") != "Win64" ||
        metadata::role(field("TargetType")) != identity.role ||
        metadata::configuration(field("Configuration")) != identity.configuration)
    {
        return Result<bool>::success(false);
    }

    if (architecture.empty())
    {
        return Result<bool>::success(true);
    }

    auto wanted = dh::build::architecture_name(identity.architecture);
    if (auto *error = wanted.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    return Result<bool>::success(architecture == *wanted.value_if());
}

Result<bool> matches_staged_receipt(const fs::path &receipt, const fs::path &project,
                                    const fs::path &executable, std::string_view target, bool engine_launch,
                                    const build::Identity &identity, bool named,
                                    const SelectedPackageBuild &build,
                                    const artifacts::FileInventory::mapped_type &evidence)
{
    auto plain = require_plain_path(receipt);
    if (auto *error = plain.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    auto text = platform::read_metadata(receipt, "Unreal metadata");
    if (auto *error = text.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    auto parsed = metadata::json_fields(*text.value_if());
    if (auto *error = parsed.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto &fields = *parsed.value_if();
    const auto field = [&](std::string_view key) { return metadata::json_string(fields, key).value_or(""); };
    const auto architecture = field("Architecture");
    if (named || supports_io_store(build))
    {
        auto launch = matches_staged_launch(fields, engine_launch, receipt, project, executable);
        if (!launch || !*launch.value_if())
        {
            return launch;
        }
    }

    if (supports_io_store(build))
    {
        auto binary =
            matches_staged_binary(fields, architecture, identity, build, receipt, executable, evidence);
        if (!binary || !*binary.value_if())
        {
            return binary;
        }
    }

    return matches_receipt_identity(fields, target, architecture, identity);
}

} // namespace

Result<StagedGame> staged_game(const fs::path &stage, const fs::path &project,
                               const dh::ResolvedBuild &variant)
{
    using namespace dh::build;
    auto stem = platform::path_to_utf8(project.stem());
    if (auto *error = stem.error_if())
    {
        return Result<StagedGame>::failure(std::move(*error));
    }

    const auto &name = variant.target ? *variant.target : *stem.value_if();
    const auto configuration = variant.specification.configuration;
    auto binary = name;
    if (configuration != BuildConfiguration::Development)
    {
        auto label = configuration_label(configuration);
        if (auto *error = label.error_if())
        {
            return Result<StagedGame>::failure(std::move(*error));
        }

        binary += "-Win64-" + std::string(*label.value_if());
    }

    const auto platform_root = stage / windows_game_stage;
    auto filename = platform::path_from_utf8(binary + ".exe");
    if (auto *error = filename.error_if())
    {
        return Result<StagedGame>::failure(std::move(*error));
    }

    const auto project_game =
        platform_root / project.stem() / staged_binaries_directory / *filename.value_if();
    if (!variant.target || name != stock_game_target)
    {
        return Result<StagedGame>::success(StagedGame{project_game});
    }

    const auto engine_game = platform_root / "Engine" / staged_binaries_directory / *filename.value_if();
    const auto exists = [](const fs::path &path) -> Result<bool> {
        std::error_code status;
        const auto is_file = fs::is_regular_file(path, status);
        if (status && status != std::errc::no_such_file_or_directory)
        {
            return Result<bool>::failure(
                {ErrorCode::IoFailure, "Cannot inspect staged executable: " + status.message()});
        }

        return Result<bool>::success(is_file);
    };
    auto project_executable = exists(project_game);
    if (auto *error = project_executable.error_if())
    {
        return Result<StagedGame>::failure(std::move(*error));
    }

    auto engine_executable = exists(engine_game);
    if (auto *error = engine_executable.error_if())
    {
        return Result<StagedGame>::failure(std::move(*error));
    }

    if (*project_executable.value_if() == *engine_executable.value_if())
    {
        return Result<StagedGame>::failure(
            {ErrorCode::DependencyFailure, "Expected one staged executable for " + binary});
    }

    // The stock game needs the same relative project argument as the Windows bootstrapper.
    auto argument = fs::path("../../..") / project.stem() / project.filename();
    auto text = platform::path_to_utf8(argument.make_preferred());
    if (auto *error = text.error_if())
    {
        return Result<StagedGame>::failure(std::move(*error));
    }

    return Result<StagedGame>::success(
        StagedGame{*project_executable.value_if() ? project_game : engine_game, std::move(*text.value_if())});
}

// UAT keeps target receipts with the build outputs. Correlate them with executables
// recorded in the strict stage inventory, ignoring receipts for unstaged binaries.
Result<std::optional<std::string>> staged_target(const fs::path &engine, const fs::path &project,
                                                 const dh::build::Identity &identity,
                                                 const StageInventory &inventory, bool named,
                                                 const SelectedPackageBuild &build)
{
    const auto project_binaries = project.parent_path() / staged_binaries_directory;
    const auto engine_binaries = engine / "Engine" / staged_binaries_directory;
    const auto project_stage = fs::path(windows_game_stage) / project.stem() / staged_binaries_directory;
    const auto engine_stage = fs::path(windows_game_stage) / "Engine" / staged_binaries_directory;
    std::string suffix;
    if (identity.configuration != dh::build::BuildConfiguration::Development)
    {
        auto configuration = dh::build::configuration_label(identity.configuration);
        if (auto *error = configuration.error_if())
        {
            return Result<std::optional<std::string>>::failure(std::move(*error));
        }

        suffix = "-Win64-" + std::string(*configuration.value_if());
    }

    std::set<std::string> targets;
    for (const auto &[name, evidence] : inventory.files)
    {
        auto candidate = staged_candidate(name, evidence.bytes, project_stage, engine_stage, suffix);
        if (auto *error = candidate.error_if())
        {
            return Result<std::optional<std::string>>::failure(std::move(*error));
        }

        if (!*candidate.value_if())
        {
            continue;
        }

        auto &[target, executable] = **candidate.value_if();
        auto resolved = staged_receipt_path(target, suffix, project_binaries, engine_binaries);
        if (auto *error = resolved.error_if())
        {
            return Result<std::optional<std::string>>::failure(std::move(*error));
        }

        if (resolved.value_if()->empty())
        {
            continue;
        }

        const auto &receipt = *resolved.value_if();
        auto matched = matches_staged_receipt(receipt, project, executable, target,
                                              executable.parent_path() == engine_stage, identity, named,
                                              build, evidence);
        if (auto *error = matched.error_if())
        {
            return Result<std::optional<std::string>>::failure(std::move(*error));
        }

        if (*matched.value_if())
        {
            targets.insert(std::move(target));
        }
    }

    return Result<std::optional<std::string>>::success(targets.size() == 1 ? std::optional(*targets.begin())
                                                                           : std::nullopt);
}
} // namespace dh::unreal_detail
