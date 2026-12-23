#include "selected_package.hpp"
#include <platform_contracts/windows_observation.hpp>
#include <ranges>
#include <result/throwing_boundary.hpp>

namespace fs = std::filesystem;

namespace dh
{
void validate_unreal_package_output(const fs::path &project, const fs::path &output)
{
    auto ancestor = fs::weakly_canonical(output);
    while (ancestor != ancestor.root_path())
    {
        if (fs::is_directory(ancestor))
        {
            for (const auto *name : unreal_detail::project_inputs)
            {
                const auto input = project.parent_path() / name;
                if (fs::exists(input) && fs::equivalent(ancestor, input))
                {
                    throw std::runtime_error("Package output is inside a project input directory: " +
                                             input.string());
                }
            }
        }

        ancestor = ancestor.parent_path();
    }
}

} // namespace dh

namespace dh::unreal_detail
{
using unreal_discovery::selected_package_build;
using unreal_discovery::source_package_build;
using unreal_discovery::supports_io_store;

void require_plain_path(const fs::path &path)
{
    if (!platform::readable_windows_path_without_reparse_point(path))
    {
        throw std::runtime_error("Unreadable or linked package input or evidence: " + path.string());
    }
}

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

    void cook();
    void record_engine_startup();
    void inspect();
    void qualify_target(const fs::path &engine_root, build::Identity &identity, bool capture);
    void boot();
    bool ready(bool strict, const std::optional<ContentReport> &policy) const;
    void evaluate_policy(const build::Identity &identity, std::optional<ContentReport> &policy);
    artifacts::VerifiedProduct verify(build::Identity identity, std::optional<ContentReport> &policy,
                                      const std::optional<source_control::EngineImport> &engine_import,
                                      source_control::InspectProject inspect_project);
};

void PackageProducts::cook()
{
    if (options.scenes.empty())
    {
        throw std::runtime_error("Selected packaging requires an explicit scene set");
    }

    std::string maps;
    for (const auto &scene : options.scenes)
    {
        dh::require_unreal_game_map(scene.asset_id);

        maps += maps.empty() ? "" : "+";
        maps += scene.asset_id;
    }

    selected = dh::selected_package_roots(options);
    prepare_package_project(source, project, options);
    if (fs::is_directory(project.parent_path() / "Source"))
    {
        invoke_uat(tools, output, "build-editor",
                   {"BuildTarget", "-target=Editor", "-project=" + utf8(project), "-notools", "-unattended",
                    "-nop4"},
                   process);
    }

    const auto project_list =
        list_cook(tools, project, output, "source-cook-list", maps, true, build.cook_instigators, process);
    dh::cook_list_packages(project_list, selected);
    const auto source_graph = read_source_graph(project);
    expected = dh::expected_packages(source_graph, selected, {});
    require_supported_dependencies(source_graph, expected);
    record_engine_startup();

    auto args = package_variant_arguments(variant, host, project, stage);
    args.insert(args.end(),
                {"-unrealexe=" + utf8(tools.editor), "-map=" + maps, "-SkipCookingEditorContent"});
    if (requested != PackageContainer::ProjectDefault)
    {
        args.emplace_back(requested == PackageContainer::IoStore ? "-iostore" : "-skipiostore");
    }

    invoke_uat(tools, output, "uat", std::move(args), process);
}

void PackageProducts::inspect()
{
    const auto project_name = utf8(source.stem());
    try
    {
        inspect_stage(tools, output, stage, project_name, build, requested, inventory, process);
    }
    catch (const std::exception &e)
    {
        errors.emplace_back(e.what());
    }

    const auto observed_ids = std::views::keys(inventory.packages);
    comparison = dh::compare_packages(expected, {observed_ids.begin(), observed_ids.end()});
    for (const auto &scene : options.scenes)
    {
        const auto id = dh::package_id(scene.asset_id);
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
        try
        {
            const auto observed = staged_target(engine_root, project, identity, inventory,
                                                variant.specification.target.has_value(), build);
            if (require_target_evidence && (!observed || (identity.target && observed != identity.target)))
            {
                errors.emplace_back(
                    "Staged executable and target receipt do not match the qualified package identity");
            }

            if (observed && !variant.specification.target)
            {
                identity.target = observed;
            }
        }
        catch (const std::exception &error)
        {
            if (require_target_evidence)
            {
                errors.emplace_back(error.what());
            }
        }
    }
}

void PackageProducts::boot()
{
    if (options.boot && (!variant.specification.target || errors.empty()))
    {
        try
        {
            const auto game = staged_game(stage, source, variant);
            require_plain_path(game.executable);
            if (!fs::is_regular_file(game.executable) || fs::file_size(game.executable) == 0)
            {
                throw std::runtime_error("Missing staged game executable: " + utf8(game.executable));
            }

            boot_executable = game.executable.lexically_relative(stage);
            verify_package_boot(game, output, process, build.boot_shader_model);
            booted = dh::package_booted(read_evidence(output / "boot.game.log"), options.boot->asset_id);
            if (!*booted)
            {
                errors.emplace_back("Packaged game did not boot " + options.boot->asset_id);
            }
        }
        catch (const std::exception &e)
        {
            errors.emplace_back(e.what());
        }
    }
}

void PackageProducts::record_engine_startup()
{
    const auto baseline = output / "engine-startup/EngineStartup.uproject";
    create_fresh_directory(baseline.parent_path());
    write_evidence(baseline, build.startup_project);
    const auto startup_list = list_cook(tools, baseline, output, "engine-startup", "/Engine/Maps/Entry",
                                        false, build.cook_instigators, process);
    for (auto &[id, evidence] : dh::cook_list_packages(
             startup_list, {{"/engine/maps/entry", "Installed BaseEngine.ini ServerDefaultMap"}}))
    {
        if (id.starts_with("/engine/"))
        {
            evidence.required = false;
            expected.try_emplace(id, std::move(evidence));
        }
    }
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

    try
    {
        policy = write_content_report(output, *options.content_policy, identity, expected, inventory,
                                      selected, comparison, inventory_complete);
    }
    catch (const std::exception &error)
    {
        errors.emplace_back(error.what());
        return;
    }

    if (policy->blocked)
    {
        errors.emplace_back("Content policy @" + options.content_policy->name + " blocked with " +
                            std::to_string(policy->blocked) + " finding(s). See content-report.json.");
    }
}

artifacts::VerifiedProduct PackageProducts::verify(
    build::Identity identity, std::optional<ContentReport> &policy,
    const std::optional<source_control::EngineImport> &engine_import,
    source_control::InspectProject inspect_project)
{
    if (const auto &snapshot = options.project_snapshot;
        snapshot && dh::legacy::value_or_throw(inspect_project({source})).perforce != snapshot)
    {
        throw std::runtime_error("Perforce project source changed during package verification");
    }

    const bool legacy_schema1 = *inventory.mode == PackageContainer::Pak && &build != &source_package_build &&
                                !variant.specification.target &&
                                identity.configuration == build::BuildConfiguration::Development;
    const auto qualified_engine = qualified_unreal_identity(build.build);
    return StrictPackageVerification::product(
        source, stage, std::move(identity), std::move(inventory.files), options,
        qualified_engine.source_revision.hex.empty() ? std::to_string(qualified_engine.changelist)
                                                     : std::string(qualified_engine.source_revision.hex),
        *inventory.mode, legacy_schema1 && !policy && !options.project_snapshot && !engine_import,
        policy ? std::optional(std::move(policy->qualification)) : std::nullopt, engine_import,
        qualified_engine.changelist);
}

engine::CompletedOperation package_selected(const UnrealTools &selected_tools, HostTarget target,
                                            const ResolvedBuild &variant,
                                            const ResolvedPackageOptions &options, const fs::path &source,
                                            const fs::path &output,
                                            std::optional<dh::artifacts::VerifiedProduct> *verified,
                                            const UnrealProcessContext &process)
{
    const auto &engine_root = selected_tools.root;
    std::optional<dh::source_control::EngineImport> engine_import;
    const auto *build =
        selected_package_build(engine_root, target, &engine_import, selected_tools.engine_source);
    const auto requested =
        require_selected_build(build != nullptr, build && supports_io_store(*build), options);
    const auto tools = locate(engine_root, target);
    dh::validate_unreal_package_output(source, output);
    create_fresh_directory(output);
    PackageProducts products{tools, *build, variant, options, source, output, process, target, requested};
    const bool strict = options.strict.value_or(false);
    std::optional<ContentReport> policy;
    auto identity = dh::legacy::value_or_throw(variant.identity(unreal_provider));
    identity.engine_build = build->label;
    const auto write_report = [&](std::string_view status) {
        write_inventory(output, *build, identity, products.boot_executable, products.expected,
                        products.inventory, products.comparison, status, products.booted, products.errors,
                        options.name, requested, policy, selected_tools.git_workspace);
    };
    try
    {
        products.cook();
    }
    catch (const std::exception &error)
    {
        products.errors.emplace_back(error.what());
        products.evaluate_policy(identity, policy);
        write_report("failed");
        return {1, {}, error.what()};
    }

    products.inspect();
    products.qualify_target(engine_root, identity, strict && verified);
    products.boot();

    products.evaluate_policy(identity, policy);
    const bool ok = products.ready(strict, policy);
    write_report(ok ? (strict ? "verified" : "selection-checked") : "failed");
    if (ok && strict && verified)
    {
        verified->emplace(
            products.verify(std::move(identity), policy, engine_import, selected_tools.project_source));
    }

    return {0, engine::package_evidence(ok, products.stage, strict)};
}
} // namespace dh::unreal_detail
