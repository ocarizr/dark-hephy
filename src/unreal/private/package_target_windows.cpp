#include "selected_package.hpp"
#include "target_metadata.hpp"
#include <platform_contracts/legacy/paths.hpp>
#include <result/throwing_boundary.hpp>

namespace dh::unreal_detail
{
namespace metadata = unreal_target_metadata;
using unreal_discovery::supports_io_store;

namespace
{
bool matches_staged_binary(const metadata::Fields &fields, std::string_view architecture,
                           const build::Identity &identity, const SelectedPackageBuild &build,
                           const fs::path &receipt, const fs::path &executable,
                           const artifacts::FileInventory::mapped_type &evidence)
{
    const auto engine_identity = dh::qualified_unreal_identity(build.build);
    const auto version = fields.find("Version");
    if (version == fields.end())
    {
        return false;
    }

    const auto observed = dh::legacy::metadata_or_throw(metadata::json_fields(version->second));
    const auto equals = [&](std::string_view key, unsigned number) {
        const auto found = observed.find(key);
        return found != observed.end() && found->second == std::to_string(number);
    };
    const auto build_id = metadata::json_string(observed, "BuildId");
    const auto binary = receipt.parent_path() / executable.filename();
    if (architecture != dh::legacy::value_or_throw(dh::build::architecture_name(identity.architecture)) ||
        !equals("MajorVersion", engine_identity.version.major) ||
        !equals("MinorVersion", engine_identity.version.minor) ||
        !equals("PatchVersion", engine_identity.version.patch) ||
        !equals("Changelist", engine_identity.changelist) ||
        (!engine_identity.build_id.empty() && build_id != engine_identity.build_id) ||
        !fs::is_regular_file(binary))
    {
        return false;
    }

    require_plain_path(binary);
    if (dh::artifacts::measure(binary) != evidence)
    {
        return false;
    }

    return true;
}

bool matches_staged_launch(const metadata::Fields &fields, bool engine_launch, const fs::path &receipt,
                           const fs::path &project, const fs::path &executable)
{
    const auto field = [&](std::string_view key) { return metadata::json_string(fields, key).value_or(""); };
    const auto launch_marker = engine_launch ? "$(EngineDir)/" : "$(ProjectDir)/";
    const auto launch = std::string(launch_marker) + "Binaries/Win64/" + utf8(executable.filename());
    const auto receipt_project = field("Project");
    return field("Launch") == launch &&
           (receipt_project.empty()
                ? engine_launch
                : fs::equivalent(receipt.parent_path() / dh::from_utf8(receipt_project), project));
}

bool matches_staged_receipt(const fs::path &receipt, const fs::path &project, const fs::path &executable,
                            std::string_view target, bool engine_launch, const build::Identity &identity,
                            bool named, const SelectedPackageBuild &build,
                            const artifacts::FileInventory::mapped_type &evidence)
{
    require_plain_path(receipt);
    const auto text = metadata::read(receipt);
    const auto fields = dh::legacy::metadata_or_throw(metadata::json_fields(text));
    const auto field = [&](std::string_view key) { return metadata::json_string(fields, key).value_or(""); };
    const auto architecture = field("Architecture");
    if ((named || supports_io_store(build)) &&
        !matches_staged_launch(fields, engine_launch, receipt, project, executable))
    {
        return false;
    }

    if (supports_io_store(build) &&
        !matches_staged_binary(fields, architecture, identity, build, receipt, executable, evidence))
    {
        return false;
    }

    return field("TargetName") == target && field("Platform") == "Win64" &&
           metadata::role(field("TargetType")) == identity.role &&
           metadata::configuration(field("Configuration")) == identity.configuration &&
           (architecture.empty() ||
            architecture == dh::legacy::value_or_throw(dh::build::architecture_name(identity.architecture)));
}

} // namespace

StagedGame staged_game(const fs::path &stage, const fs::path &project, const dh::ResolvedBuild &variant)
{
    using namespace dh::build;
    const auto name = variant.target.value_or(utf8(project.stem()));
    const auto configuration = variant.specification.configuration;
    auto binary = name;
    if (configuration != BuildConfiguration::Development)
    {
        binary += "-Win64-" +
                  std::string(dh::legacy::value_or_throw(dh::build::configuration_label(configuration)));
    }

    const auto platform_root = stage / windows_game_stage;
    const auto filename = dh::from_utf8(binary + ".exe");
    const auto project_game = platform_root / project.stem() / staged_binaries_directory / filename;
    if (!variant.target || name != stock_game_target)
    {
        return {project_game};
    }

    const auto engine_game = platform_root / "Engine" / staged_binaries_directory / filename;
    const bool project_executable = fs::is_regular_file(project_game);
    const bool engine_executable = fs::is_regular_file(engine_game);
    if (project_executable == engine_executable)
    {
        throw std::runtime_error("Expected one staged executable for " + binary);
    }

    // The stock game needs the same relative project argument as the Windows bootstrapper.
    auto argument = fs::path("../../..") / project.stem() / project.filename();
    return {project_executable ? project_game : engine_game, utf8(argument.make_preferred())};
}

// UAT keeps target receipts with the build outputs. Correlate them with executables
// recorded in the strict stage inventory, ignoring receipts for unstaged binaries.
std::optional<std::string> staged_target(const fs::path &engine, const fs::path &project,
                                         const dh::build::Identity &identity, const StageInventory &inventory,
                                         bool named, const SelectedPackageBuild &build)
{
    const auto project_binaries = project.parent_path() / staged_binaries_directory;
    const auto engine_binaries = engine / "Engine" / staged_binaries_directory;
    const auto project_stage = fs::path(windows_game_stage) / project.stem() / staged_binaries_directory;
    const auto engine_stage = fs::path(windows_game_stage) / "Engine" / staged_binaries_directory;
    std::string suffix;
    if (identity.configuration != dh::build::BuildConfiguration::Development)
    {
        suffix =
            "-Win64-" +
            std::string(dh::legacy::value_or_throw(dh::build::configuration_label(identity.configuration)));
    }

    std::set<std::string> targets;
    for (const auto &[name, evidence] : inventory.files)
    {
        const auto executable = dh::from_utf8(name);
        const auto parent = executable.parent_path();
        if (evidence.bytes == 0 || executable.extension() != ".exe" ||
            (parent != project_stage && parent != engine_stage))
        {
            continue;
        }

        auto target = utf8(executable.stem());
        if (!target.ends_with(suffix))
        {
            continue;
        }

        target.resize(target.size() - suffix.size());
        if (target.empty() || (parent == engine_stage && target != stock_game_target))
        {
            continue;
        }

        const auto receipt_name = dh::from_utf8(target + suffix + ".target");
        auto receipt = project_binaries / receipt_name;
        if (!fs::is_regular_file(receipt) && target == stock_game_target)
        {
            receipt = engine_binaries / receipt_name;
        }

        if (!fs::is_regular_file(receipt))
        {
            continue;
        }

        if (matches_staged_receipt(receipt, project, executable, target, parent == engine_stage, identity,
                                   named, build, evidence))
        {
            targets.insert(std::move(target));
        }
    }

    return targets.size() == 1 ? std::optional(*targets.begin()) : std::nullopt;
}
} // namespace dh::unreal_detail
