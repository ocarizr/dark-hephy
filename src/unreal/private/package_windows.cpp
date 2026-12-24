#include "selected_package.hpp"
#include <platform_contracts/paths.hpp>
#include <ranges>

namespace dh::unreal_detail
{
using unreal_discovery::selected_package_build;
using unreal_discovery::source_package_build;
using unreal_discovery::supports_io_store;

struct PackageProducts
{
    const UnrealTools &tools;
    const SelectedPackageBuild &build;
    const ResolvedBuild &variant;
    const ResolvedPackageOptions &options;
    const fs::path &source;
    const fs::path &output;
    const UnrealProcessContext &process;
    HostTarget host;
    PackageContainer requested;
    fs::path project = output / "project" / source.filename();
    fs::path stage = output / stage_directory;
    dh::ExpectedPackages expected{};
    StageInventory inventory{};
    dh::PackageReasons selected{};
    dh::PackageComparison comparison{};
    std::optional<bool> booted = options.boot ? std::optional(false) : std::nullopt;
    std::vector<std::string> errors{};
    fs::path boot_executable{};
    bool inventory_complete = false;

    Result<void> cook();
    Result<void> build_cook_editor();
    Result<void> read_cook_expectations(const std::string &maps);
    Result<void> record_engine_startup();
    void inspect();
    void qualify_target(const fs::path &engine_root, build::Identity &identity, bool capture);
    void boot();
    Result<bool> verify_boot();
    bool ready(bool strict, const std::optional<ContentReport> &policy) const;
    void evaluate_policy(const build::Identity &identity, std::optional<ContentReport> &policy);
    Result<artifacts::VerifiedProduct> verify(
        build::Identity identity, std::optional<ContentReport> &policy,
        const std::optional<source_control::EngineImport> &engine_import,
        source_control::InspectProject inspect_project);
};

Result<void> PackageProducts::cook()
{
    if (options.scenes.empty())
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, "Selected packaging requires an explicit scene set"});
    }

    std::string maps;
    for (const auto &scene : options.scenes)
    {
        auto map = require_unreal_game_map(scene.asset_id);
        if (auto *error = map.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        maps += maps.empty() ? "" : "+";
        maps += scene.asset_id;
    }

    auto selection = selected_package_roots(options);
    if (auto *error = selection.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    selected = std::move(*selection.value_if());
    auto prepared = prepare_package_project(source, project, options);
    if (auto *error = prepared.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto editor_build = build_cook_editor();
    if (auto *error = editor_build.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto qualified = read_cook_expectations(maps);
    if (auto *error = qualified.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto arguments = package_variant_arguments(variant, host, project, stage);
    if (auto *error = arguments.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto &args = *arguments.value_if();
    auto editor = platform::path_to_utf8(tools.editor);
    if (auto *error = editor.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    args.insert(args.end(),
                {"-unrealexe=" + *editor.value_if(), "-map=" + maps, "-SkipCookingEditorContent"});
    if (requested != PackageContainer::ProjectDefault)
    {
        args.emplace_back(requested == PackageContainer::IoStore ? "-iostore" : "-skipiostore");
    }

    return invoke_uat(tools, output, "uat", std::move(args), process);
}

Result<void> PackageProducts::build_cook_editor()
{
    std::error_code status;
    if (fs::is_directory(project.parent_path() / "Source", status))
    {
        auto name = platform::path_to_utf8(project);
        if (auto *error = name.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto built = invoke_uat(tools, output, "build-editor",
                                {"BuildTarget", "-target=Editor", "-project=" + *name.value_if(), "-notools",
                                 "-unattended", "-nop4"},
                                process);
        if (auto *error = built.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    if (status && status != std::errc::no_such_file_or_directory)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Cannot inspect staged package project: " + status.message()});
    }

    return Result<void>::success();
}

Result<void> PackageProducts::read_cook_expectations(const std::string &maps)
{
    auto project_list =
        list_cook(tools, project, output, "source-cook-list", maps, true, build.cook_instigators, process);
    if (auto *error = project_list.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto logged = cook_list_packages(*project_list.value_if(), selected);
    if (auto *error = logged.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto source_graph = read_source_graph(project);
    if (auto *error = source_graph.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto graph = expected_packages(*source_graph.value_if(), selected, {});
    if (auto *error = graph.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    expected = std::move(*graph.value_if());
    auto checked = require_supported_dependencies(*source_graph.value_if(), expected);
    if (auto *error = checked.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return record_engine_startup();
}

void PackageProducts::inspect()
{
    auto project_name = platform::path_to_utf8(source.stem());
    if (auto *error = project_name.error_if())
    {
        errors.emplace_back(std::move(error->message));
    }
    else
    {
        auto inspected = inspect_stage(tools, output, stage, *project_name.value_if(), build, requested,
                                       inventory, process);
        if (auto *inspection_error = inspected.error_if())
        {
            errors.emplace_back(std::move(inspection_error->message));
        }
    }

    const auto observed_ids = std::views::keys(inventory.packages);
    comparison = dh::compare_packages(expected, {observed_ids.begin(), observed_ids.end()});
    for (const auto &scene : options.scenes)
    {
        auto package = package_id(scene.asset_id);
        if (auto *error = package.error_if())
        {
            errors.emplace_back(std::move(error->message));
            continue;
        }

        const auto &id = *package.value_if();
        const auto found = inventory.packages.find(id);
        if (found != inventory.packages.end() && !found->second.package.map)
        {
            errors.emplace_back("Selected package is not a map: " + id);
        }
    }

    inventory_complete = errors.empty() && comparison.missing.empty();
}

void PackageProducts::qualify_target(const fs::path &engine_root, build::Identity &identity, bool capture)
{
    if (errors.empty())
    {
        const bool require_target_evidence =
            supports_io_store(build) || variant.specification.target || (capture && identity.target);
        auto checked = staged_target(engine_root, project, identity, inventory,
                                     variant.specification.target.has_value(), build);
        if (auto *error = checked.error_if())
        {
            if (require_target_evidence)
            {
                errors.emplace_back(std::move(error->message));
            }

            return;
        }

        auto &observed = *checked.value_if();
        if (require_target_evidence && (!observed || (identity.target && observed != identity.target)))
        {
            errors.emplace_back(
                "Staged executable and target receipt do not match the qualified package identity");
        }

        if (observed && !variant.specification.target)
        {
            identity.target = std::move(observed);
        }
    }
}

void PackageProducts::boot()
{
    if (options.boot && (!variant.specification.target || errors.empty()))
    {
        auto observed = verify_boot();
        if (auto *error = observed.error_if())
        {
            errors.emplace_back(std::move(error->message));
            return;
        }

        booted = *observed.value_if();
        if (!*booted)
        {
            errors.emplace_back("Packaged game did not boot " + options.boot->asset_id);
        }
    }
}

Result<bool> PackageProducts::verify_boot()
{
    auto selected_game = staged_game(stage, source, variant);
    if (auto *error = selected_game.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto &game = *selected_game.value_if();
    auto plain = require_plain_path(game.executable);
    if (auto *error = plain.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    std::error_code status;
    if (!fs::is_regular_file(game.executable, status) || fs::file_size(game.executable, status) == 0 ||
        status)
    {
        auto name = platform::path_to_utf8(game.executable);
        return Result<bool>::failure(
            {ErrorCode::DependencyFailure, name ? "Missing staged game executable: " + *name.value_if()
                                                : "Missing staged game executable"});
    }

    boot_executable = game.executable.lexically_relative(stage);
    auto launched = verify_package_boot(game, output, process, build.boot_shader_model);
    if (auto *error = launched.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    auto text = read_evidence(output / "boot.game.log");
    if (auto *error = text.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    return package_booted(*text.value_if(), options.boot->asset_id);
}

Result<void> PackageProducts::record_engine_startup()
{
    const auto baseline = output / "engine-startup/EngineStartup.uproject";
    auto created = create_fresh_directory(baseline.parent_path());
    if (auto *error = created.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto written = write_evidence(baseline, build.startup_project);
    if (auto *error = written.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto startup_list = list_cook(tools, baseline, output, "engine-startup", "/Engine/Maps/Entry", false,
                                  build.cook_instigators, process);
    if (auto *error = startup_list.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto packages = cook_list_packages(*startup_list.value_if(),
                                       {{"/engine/maps/entry", "Installed BaseEngine.ini ServerDefaultMap"}});
    if (auto *error = packages.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    for (auto &[id, evidence] : *packages.value_if())
    {
        if (id.starts_with("/engine/"))
        {
            evidence.required = false;
            expected.try_emplace(id, std::move(evidence));
        }
    }

    return Result<void>::success();
}

bool PackageProducts::ready(bool strict, const std::optional<ContentReport> &policy) const
{
    return errors.empty() && comparison.missing.empty() &&
           (!strict || (policy ? comparison.verified(policy->explained) : comparison.verified()));
}

void PackageProducts::evaluate_policy(const build::Identity &identity, std::optional<ContentReport> &policy)
{
    if (!options.content_policy)
    {
        return;
    }

    auto observed = write_content_report(output, *options.content_policy, identity, expected, inventory,
                                         selected, comparison, inventory_complete);
    if (auto *error = observed.error_if())
    {
        errors.emplace_back(std::move(error->message));
        return;
    }

    policy.emplace(std::move(*observed.value_if()));
    if (policy->blocked)
    {
        errors.emplace_back("Content policy @" + options.content_policy->name + " blocked with " +
                            std::to_string(policy->blocked) + " finding(s). See content-report.json.");
    }
}

Result<artifacts::VerifiedProduct> PackageProducts::verify(
    build::Identity identity, std::optional<ContentReport> &policy,
    const std::optional<source_control::EngineImport> &engine_import,
    source_control::InspectProject inspect_project)
{
    if (const auto &snapshot = options.project_snapshot)
    {
        constexpr auto changed = "Perforce project source changed during package verification";
        if (!inspect_project)
        {
            return Result<artifacts::VerifiedProduct>::failure({ErrorCode::Unavailable, changed});
        }

        auto observed = inspect_project({source});
        if (auto *error = observed.error_if())
        {
            return Result<artifacts::VerifiedProduct>::failure(std::move(*error));
        }

        if (observed.value_if()->perforce != snapshot)
        {
            return Result<artifacts::VerifiedProduct>::failure({ErrorCode::DependencyFailure, changed});
        }
    }

    if (!inventory.mode)
    {
        return Result<artifacts::VerifiedProduct>::failure(
            {ErrorCode::InvalidState, "Verified package requires container evidence"});
    }

    const bool legacy_schema1 = *inventory.mode == PackageContainer::Pak && &build != &source_package_build &&
                                !variant.specification.target &&
                                identity.configuration == build::BuildConfiguration::Development;
    auto qualified = qualified_unreal_identity(build.build);
    if (auto *error = qualified.error_if())
    {
        return Result<artifacts::VerifiedProduct>::failure(std::move(*error));
    }

    const auto &qualified_engine = *qualified.value_if();
    return StrictPackageVerification::product(
        source, stage, std::move(identity), std::move(inventory.files), options,
        qualified_engine.source_revision.hex.empty() ? std::to_string(qualified_engine.changelist)
                                                     : std::string(qualified_engine.source_revision.hex),
        *inventory.mode, legacy_schema1 && !policy && !options.project_snapshot && !engine_import,
        policy ? std::optional(std::move(policy->qualification)) : std::nullopt, engine_import,
        qualified_engine.changelist);
}

namespace
{
Result<UnrealTools> prepare_selected_package(const fs::path &engine_root, HostTarget target,
                                             const fs::path &source, const fs::path &output)
{
    auto located = locate(engine_root, target);
    if (auto *error = located.error_if())
    {
        return Result<UnrealTools>::failure(std::move(*error));
    }

    auto path = validate_unreal_package_output(source, output);
    if (auto *error = path.error_if())
    {
        return Result<UnrealTools>::failure(std::move(*error));
    }

    auto created = create_fresh_directory(output);
    if (auto *error = created.error_if())
    {
        return Result<UnrealTools>::failure(std::move(*error));
    }

    return located;
}

Result<void> inspect_selected_package(PackageProducts &products, const fs::path &root,
                                      build::Identity &identity, bool capture)
{
    const auto cancelled = [&] { return products.process.cancelled && products.process.cancelled(); };
    products.inspect();
    if (!cancelled())
    {
        products.qualify_target(root, identity, capture);
        products.boot();
    }

    if (cancelled())
    {
        return Result<void>::failure({ErrorCode::Cancelled, "Run cancelled"});
    }

    return Result<void>::success();
}

Result<void> record_selected_product(PackageProducts &products, build::Identity identity,
                                     std::optional<ContentReport> &policy,
                                     const std::optional<source_control::EngineImport> &engine_import,
                                     source_control::InspectProject inspect_source,
                                     std::optional<artifacts::VerifiedProduct> *verified)
{
    if (!verified || !products.options.strict.value_or(false))
    {
        return Result<void>::success();
    }

    auto product = products.verify(std::move(identity), policy, engine_import, inspect_source);
    if (auto *error = product.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    verified->emplace(std::move(*product.value_if()));
    return Result<void>::success();
}

bool supports_io_store(const SelectedPackageBuild *build)
{
    return build && supports_io_store(*build);
}

} // namespace

Result<engine::CompletedOperation> package_selected(const UnrealTools &selected_tools, HostTarget target,
                                                    const ResolvedBuild &variant,
                                                    const ResolvedPackageOptions &options,
                                                    const fs::path &source, const fs::path &output,
                                                    std::optional<dh::artifacts::VerifiedProduct> *verified,
                                                    const UnrealProcessContext &process)
{
    const auto &engine_root = selected_tools.root;
    std::optional<dh::source_control::EngineImport> engine_import;
    auto qualified =
        selected_package_build(engine_root, target, &engine_import, selected_tools.engine_source);
    if (auto *error = qualified.error_if())
    {
        return Result<engine::CompletedOperation>::failure(std::move(*error));
    }

    const auto *build = *qualified.value_if();
    auto requested = require_selected_build(build != nullptr, supports_io_store(build), options);
    if (auto *error = requested.error_if())
    {
        return Result<engine::CompletedOperation>::failure(std::move(*error));
    }

    auto located = prepare_selected_package(engine_root, target, source, output);
    if (auto *error = located.error_if())
    {
        return Result<engine::CompletedOperation>::failure(std::move(*error));
    }

    PackageProducts products{*located.value_if(),  *build, variant, options, source, output, process, target,
                             *requested.value_if()};
    const bool strict = options.strict.value_or(false);
    std::optional<ContentReport> policy;
    auto resolved = variant.identity(unreal_provider);
    if (auto *error = resolved.error_if())
    {
        return Result<engine::CompletedOperation>::failure(std::move(*error));
    }

    auto &identity = *resolved.value_if();
    identity.engine_build = build->label;
    const auto write_report = [&](std::string_view status) {
        return write_inventory(output, *build, identity, products.boot_executable, products.expected,
                               products.inventory, products.comparison, status, products.booted,
                               products.errors, options.name, *requested.value_if(), policy,
                               selected_tools.git_workspace);
    };
    auto cooked = products.cook();
    if (auto *error = cooked.error_if())
    {
        products.errors.emplace_back(error->message);
        products.evaluate_policy(identity, policy);
        auto reported = write_report("failed");
        if (auto *report_error = reported.error_if())
        {
            return Result<engine::CompletedOperation>::failure(std::move(*report_error));
        }

        if (error->code == ErrorCode::Cancelled)
        {
            return Result<engine::CompletedOperation>::failure(std::move(*error));
        }

        return Result<engine::CompletedOperation>::success(
            engine::CompletedOperation{1, {}, std::move(error->message)});
    }

    auto inspected = inspect_selected_package(products, engine_root, identity, strict && verified);
    if (auto *error = inspected.error_if())
    {
        return Result<engine::CompletedOperation>::failure(std::move(*error));
    }

    products.evaluate_policy(identity, policy);
    const bool ok = products.ready(strict, policy);
    auto reported = write_report(ok ? (strict ? "verified" : "selection-checked") : "failed");
    if (auto *error = reported.error_if())
    {
        return Result<engine::CompletedOperation>::failure(std::move(*error));
    }

    auto recorded = record_selected_product(products, std::move(identity), policy, engine_import,
                                            selected_tools.project_source, ok ? verified : nullptr);
    if (auto *error = recorded.error_if())
    {
        return Result<engine::CompletedOperation>::failure(std::move(*error));
    }

    return Result<engine::CompletedOperation>::success(
        engine::CompletedOperation{0, engine::package_evidence(ok, products.stage, strict)});
}
} // namespace dh::unreal_detail
