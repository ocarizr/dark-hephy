#include "synthetic_engine.hpp"
#include <fstream>
#include <stdexcept>

namespace dh::conformance
{
namespace
{
namespace fs = std::filesystem;
using engine::EvidenceKind;
using engine::Status;

constexpr Capability capabilities[]{Capability::EditorBuild, Capability::AssetValidation,
                                    Capability::AutomationTests, Capability::Compilation,
                                    Capability::Packaging};

std::string read(const fs::path &path)
{
    std::ifstream file(path);
    return {std::istreambuf_iterator<char>(file), {}};
}

void write(const fs::path &path, std::string_view content)
{
    std::ofstream file(path);
    file.exceptions(std::ios::failbit | std::ios::badbit);
    file << content;
    file.close();
}

std::string argument(const fs::path &path)
{
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

fs::path path_argument(const std::string &text)
{
    return fs::path(std::u8string(text.begin(), text.end()));
}

std::optional<std::string> project_name(const fs::path &project)
{
    if (project.extension() != ".synthetic" || read(project) != "Quartz\n")
    {
        return {};
    }

    return "Quartz";
}

void add_variant(engine::ProbeResult &probe, build::BuildOperation operation, build::BuildRole role,
                 std::string target, bool ready)
{
    using enum build::BuildConfiguration;
    probe.variants.push_back({{operation, role, Development, build::TargetPlatform::Windows},
                              std::move(target),
                              ready ? Status::Ready : Status::Blocked,
                              ready ? "" : "Synthetic toolchain is missing"});
}

struct Recipe
{
    Capability capability;
    EvidenceKind evidence;
};

std::optional<Recipe> recipe(Operation operation)
{
    switch (operation)
    {
    case Operation::BuildEditor:
        return Recipe{Capability::EditorBuild, EvidenceKind::Build};
    case Operation::Build:
        return Recipe{Capability::Compilation, EvidenceKind::Build};
    case Operation::Validate:
        return Recipe{Capability::AssetValidation, EvidenceKind::ToolCompletion};
    case Operation::Test:
        return Recipe{Capability::AutomationTests, EvidenceKind::Smoke};
    case Operation::Package:
        return Recipe{Capability::Packaging, EvidenceKind::Package};
    default:
        return {};
    }
}

bool selected_package(const ResolvedPackageOptions &package)
{
    return package.strict.value_or(false) || !package.scenes.empty() || package.boot || package.container ||
           package.content_policy || package.archive;
}

const engine::BuildVariant *find_variant(const engine::LowerRequest &request)
{
    if (!request.bound.build)
    {
        return nullptr;
    }

    const auto &bound = *request.bound.build;
    const auto &variants = request.probe.variants;
    const auto match = std::ranges::find_if(variants, [&](const auto &variant) {
        return variant.status == Status::Ready && variant.specification == bound.specification &&
               (!bound.target || variant.target == bound.target);
    });
    return match == variants.end() ? nullptr : &*match;
}

engine::CompletedOperation smoke(const fs::path &output, SmokeFault fault)
{
    if (fault == SmokeFault::NativeFailure)
    {
        return {47, {}, "Synthetic Smoke tool failed"};
    }

    const auto destination = fault == SmokeFault::WrongOutput ? output.parent_path() / "foreign" : output;
    fs::create_directories(destination);
    const auto report = destination / "smoke.txt";
    const auto log = destination / "smoke.log";
    write(log, fault == SmokeFault::Incomplete ? "running 1\n" : "completed 1\n");
    switch (fault)
    {
    case SmokeFault::MissingReport:
        break;
    case SmokeFault::InvalidReport:
        write(report, "invalid\n");
        break;
    case SmokeFault::Failed:
        write(report, "Quartz.Boot fail\n");
        break;
    default:
        write(report, "Quartz.Boot pass\n");
        break;
    }

    return {0, engine::SmokeEvidence{report, log, 1, engine::SmokeOutcome::Passed}};
}

bool verify_build_product(const fs::path &path)
{
    const auto name = path.stem().string();
    return (name == "QuartzPlayer" || name == "QuartzWorkbench") && read(path) == name + " development\n";
}

bool verify_smoke(const engine::SmokeEvidence &smoke)
{
    return smoke.count == 1 && read(smoke.report) == "Quartz.Boot pass\n" &&
           read(smoke.log) == "completed 1\n";
}
} // namespace

EngineAdapter SyntheticEngine::describe() const
{
    return {"synthetic", capabilities, {"Synthetic"}};
}

engine::ProbeResult SyntheticEngine::probe(const engine::ProbeRequest &request) const
{
    engine::ProbeResult result{describe(), {}, {}, {}, {}};
    const auto project = project_name(request.project);
    const bool ready =
        request.host == HostTarget::Windows && project && read(request.root / "toolchain") == "ready\n";
    if (!ready)
    {
        const std::string reason =
            project ? "Synthetic toolchain or host is unavailable" : "Invalid synthetic project descriptor";
        for (const auto capability : capabilities)
        {
            result.blockers.push_back({capability, reason});
            result.requirements.push_back({capability, {environment::ObservationState::missing, {}, reason}});
        }
    }

    if (project)
    {
        result.identity = {request.root, environment::Version{1}, "synthetic-v1", {}};
        using enum build::BuildOperation;
        using enum build::BuildRole;
        add_variant(result, Build, Game, *project + "Player", ready);
        add_variant(result, Build, Editor, *project + "Workbench", ready);
        if (request.inspect_package_variants)
        {
            add_variant(result, Package, Game, *project + "Player", ready);
        }
    }

    return result;
}

Result<engine::LoweredOperation> SyntheticEngine::lower(const engine::LowerRequest &request) const
{
    const auto spelling = operation_name(request.bound.operation);
    if (const auto *error = spelling.error_if())
    {
        throw std::logic_error(error->message);
    }

    const auto operation = *spelling.value_if();
    events.push_back("lower " + std::string(operation));
    const auto contract = recipe(request.bound.operation);
    if (!contract || selected_package(request.bound.package))
    {
        return Result<engine::LoweredOperation>::success(
            engine::LoweredOperation{Status::Unsupported,
                                     {},
                                     {},
                                     {},
                                     EvidenceKind::StrictPackage,
                                     "Synthetic engine does not support selected or strict packages"});
    }

    const auto eligibility = request.probe.eligibility(contract->capability);
    if (eligibility != Status::Ready)
    {
        return Result<engine::LoweredOperation>::success(engine::LoweredOperation{
            eligibility, {}, {}, {}, contract->evidence, "Synthetic capability is unavailable"});
    }

    std::vector<std::string> args{std::string(operation), argument(request.project),
                                  argument(request.output)};
    if (contract->evidence == EvidenceKind::Build || contract->evidence == EvidenceKind::Package)
    {
        const auto *variant = find_variant(request);
        if (!variant || !variant->target)
        {
            return Result<engine::LoweredOperation>::success(engine::LoweredOperation{
                Status::Unsupported, {}, {}, {}, contract->evidence, "Unqualified synthetic target"});
        }

        const auto &bound = *request.bound.build;
        args.push_back(*variant->target);
        const auto configuration = build::configuration_name(bound.specification.configuration);
        if (const auto *error = configuration.error_if())
        {
            throw std::invalid_argument(error->message);
        }

        args.emplace_back(*configuration.value_if());
    }

    return Result<engine::LoweredOperation>::success(engine::LoweredOperation{
        Status::Ready,
        {engine::Invocation{request.probe.identity.installation / "toolchain", std::move(args)}},
        {engine::Effect::RunTool, engine::Effect::WriteOutput},
        {request.output},
        contract->evidence});
}

engine::Collection SyntheticEngine::collect(EvidenceKind kind,
                                            const engine::CompletedOperation &completed) const
{
    auto verified = engine::collect_evidence(kind, completed);
    if (verified.status != Status::Ready)
    {
        return verified;
    }

    bool valid = false;
    switch (kind)
    {
    case EvidenceKind::ToolCompletion:
        events.emplace_back("collect validation");
        valid = std::holds_alternative<std::monostate>(verified.product);
        break;
    case EvidenceKind::Build:
        events.emplace_back("collect build");
        valid = verify_build_product(std::get<engine::BuildEvidence>(verified.product).receipt);
        break;
    case EvidenceKind::Smoke:
        events.emplace_back("collect smoke");
        valid = verify_smoke(std::get<engine::SmokeEvidence>(verified.product));
        break;
    case EvidenceKind::Package:
        events.emplace_back("collect package");
        valid = verify_build_product(std::get<engine::PackageEvidence>(verified.product).archive);
        break;
    case EvidenceKind::StrictPackage:
        return {Status::Unsupported, {}, "Synthetic engine does not verify strict inventory"};
    }

    return valid ? verified
                 : engine::Collection{Status::EvidenceUnavailable, {}, "Invalid synthetic evidence"};
}

engine::CompletedOperation SyntheticEngine::perform(const engine::Work &work) const
{
    const auto &invocation = std::get<engine::Invocation>(work);
    const auto &args = invocation.arguments;
    const auto &operation = args.at(0);
    events.push_back("run " + operation);
    const auto project = project_name(path_argument(args.at(1)));
    if (!project || read(invocation.executable) != "ready\n")
    {
        return {47, {}, "Synthetic project or toolchain changed"};
    }

    const auto output = path_argument(args.at(2));
    fs::create_directories(output);
    if (operation == "validate")
    {
        write(output / "validation.txt", "validated " + *project + "\n");
        return {0};
    }

    if (operation == "test")
    {
        return smoke(output, fault);
    }

    const bool package = operation == "package";
    const auto &target = args.at(3);
    const auto product = output / (target + (package ? ".bundle" : ".receipt"));
    write(product, target + " " + args.at(4) + "\n");
    return {0, package ? engine::Product(engine::PackageEvidence{product, false})
                       : engine::Product(engine::BuildEvidence{product})};
}
} // namespace dh::conformance
