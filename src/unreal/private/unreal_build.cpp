#include "darkhephy/platform_contracts/legacy/paths.hpp"
#include "unreal_detail.hpp"
#include "unreal_target_metadata.hpp"
#include <algorithm>
#include <fstream>
#include <set>
#include <stdexcept>

namespace dh::unreal_detail
{
namespace
{
namespace fs = std::filesystem;
namespace metadata = unreal_target_metadata;
using namespace std::string_view_literals;

constexpr auto build_manifest_filename = "ubt-manifest.xml";
constexpr auto build_report_filename = "build-result.json";
constexpr auto receipt_snapshot_filename = "target-receipt.json";
constexpr auto work_without_makefile = "-NoUBTMakefiles";
constexpr auto wait_for_unreal_build = "-WaitMutex";
constexpr auto project_directory_marker = "$(ProjectDir)/"sv;
constexpr auto engine_directory_marker = "$(EngineDir)/"sv;

enum class BuildOutcome
{
    Succeeded,
    Failed,
    Cancelled,
    Error,
    EvidenceUnavailable,
};

std::string_view outcome_name(BuildOutcome outcome)
{
    switch (outcome)
    {
    case BuildOutcome::Succeeded:
        return "succeeded";
    case BuildOutcome::Failed:
        return "failed";
    case BuildOutcome::Cancelled:
        return "cancelled";
    case BuildOutcome::Error:
        return "error";
    case BuildOutcome::EvidenceUnavailable:
        return "evidence_unavailable";
    }

    throw std::logic_error("Unknown Unreal build outcome");
}

struct BinaryProduct
{
    fs::path path;
    std::uintmax_t size;
};

struct BuildEvidence
{
    std::string target;
    fs::path receipt;
    std::vector<BinaryProduct> binaries;
    fs::path engine_launch;
};

struct BuildReport
{
    std::vector<std::string> arguments;
    BuildOutcome outcome = BuildOutcome::Error;
    std::optional<int> exit_code{};
    std::optional<BuildEvidence> evidence{};
    std::string error{};
};

std::string manifest_text(const fs::path &manifest)
{
    auto text = metadata::read(manifest);
    constexpr auto utf16le_bom = "\xff\xfe"sv;
    if (!text.starts_with(utf16le_bom))
    {
        return text;
    }

    if (text.size() % 2 != 0)
    {
        throw std::runtime_error("Invalid UTF-16 Unreal build manifest");
    }

    std::u16string wide;
    for (size_t index = utf16le_bom.size(); index < text.size(); index += 2)
    {
        const auto low = static_cast<unsigned char>(text[index]);
        const auto high = static_cast<unsigned char>(text[index + 1]);
        wide += static_cast<char16_t>(low | (high << 8));
    }

    return utf8(fs::path(wide));
}

std::string xml_path(std::string_view value)
{
    constexpr std::pair<std::string_view, char> entities[]{{"&amp;", '&'},  {"&lt;", '<'},    {"&gt;", '>'},
                                                           {"&quot;", '"'}, {"&apos;", '\''}, {"&#xD;", '\r'},
                                                           {"&#xA;", '\n'}, {"&#x9;", '\t'}};
    std::string decoded;
    while (!value.empty())
    {
        if (value.front() != '&')
        {
            decoded += value.front();
            value.remove_prefix(1);
            continue;
        }

        const auto match = std::ranges::find_if(
            entities, [&](const auto &entity) { return value.starts_with(entity.first); });
        if (match == std::end(entities))
        {
            throw std::runtime_error("Invalid path in Unreal build manifest");
        }

        decoded += match->second;
        value.remove_prefix(match->first.size());
    }

    return decoded;
}

std::set<fs::path> manifest_products(const fs::path &manifest)
{
    const auto text = manifest_text(manifest);
    constexpr auto products_tag = "<BuildProducts>"sv;
    constexpr auto product_tag = "<string>"sv;
    constexpr auto end_tag = "</string>"sv;
    const auto start = text.find(products_tag);
    const auto end = text.find("</BuildProducts>", start);
    if (start == text.npos || end == text.npos)
    {
        throw std::runtime_error("The Unreal build manifest has no build products");
    }

    const auto contents =
        std::string_view(text).substr(start + products_tag.size(), end - start - products_tag.size());
    std::set<fs::path> products;
    auto offset = contents.find_first_not_of(" \r\n\t");
    while (offset != contents.npos)
    {
        const auto close = contents.find(end_tag, offset);
        if (!contents.substr(offset).starts_with(product_tag) || close == contents.npos)
        {
            throw std::runtime_error("Invalid product entry in Unreal build manifest");
        }

        const auto entry = offset + product_tag.size();
        const auto path = from_utf8(xml_path(contents.substr(entry, close - entry)));
        if (!path.is_absolute())
        {
            throw std::runtime_error("Unreal build product path must be absolute");
        }

        products.insert(path.lexically_normal());
        offset = contents.find_first_not_of(" \r\n\t", close + end_tag.size());
    }

    return products;
}

std::string_view field(const metadata::Fields &fields, std::string_view key)
{
    return metadata::json_string(fields, key).value_or("");
}

BuildEvidence collect_evidence(const fs::path &manifest, const ResolvedBuild &build, HostTarget host,
                               const fs::path &project, const fs::path &engine)
{
    const auto products = manifest_products(manifest);
    const auto platform = build_platform_name(host);
    const auto directory = project.parent_path() / "Binaries" / platform;
    const auto engine_directory = engine / "Engine";
    const auto engine_binaries = engine_directory / "Binaries" / platform;
    const bool program = build.specification.role == build::BuildRole::Program;
    const auto is_receipt = [&](const auto &path) {
        return path.extension() == ".target" &&
               (path.parent_path() == directory || (program && path.parent_path() == engine_binaries));
    };
    const auto receipt = std::ranges::find_if(products, is_receipt);
    if (receipt == products.end() || std::ranges::any_of(std::next(receipt), products.end(), is_receipt))
    {
        throw std::runtime_error("Expected one target receipt in the Unreal build manifest");
    }

    const auto receipt_root = receipt->parent_path() == directory ? project.parent_path() : engine_directory;
    const auto canonical_receipt = fs::canonical(*receipt);
    if (canonical_receipt.parent_path() != fs::canonical(receipt->parent_path()) ||
        !artifacts::contains_path(fs::canonical(receipt_root), canonical_receipt))
    {
        throw std::runtime_error("The Unreal build receipt is outside its binaries directory");
    }

    const auto text = metadata::read(*receipt);
    const auto fields = metadata::json_fields(text);
    const auto name = field(fields, "TargetName");
    const auto architecture = field(fields, "Architecture");
    const auto receipt_project = receipt->parent_path() / from_utf8(field(fields, "Project"));
    if (name.empty() || (build.target && name != *build.target) ||
        metadata::role(field(fields, "TargetType")) != build.specification.role ||
        metadata::configuration(field(fields, "Configuration")) != build.specification.configuration ||
        field(fields, "Platform") != platform ||
        (!architecture.empty() && architecture != build::architecture_name(build::native_architecture(
                                                      build.specification.platform))) ||
        !fs::equivalent(receipt_project, project))
    {
        throw std::runtime_error("The Unreal build receipt does not match the requested project or variant");
    }

    const auto project_root = fs::canonical(project.parent_path());
    BuildEvidence evidence{std::string(name), *receipt, {}, {}};
    const auto launch_path = field(fields, "Launch");
    bool program_launch_verified = false;
    const auto entries = fields.find("BuildProducts");
    if (entries != fields.end())
    {
        for (const auto &product : metadata::json_objects(entries->second))
        {
            const auto type = field(product, "Type");
            const auto path = field(product, "Path");
            const bool engine_program_launch = program && type == "Executable" && path == launch_path &&
                                               path.starts_with(engine_directory_marker);
            if ((type != "Executable" && type != "DynamicLibrary" && type != "StaticLibrary") ||
                (!path.starts_with(project_directory_marker) && !engine_program_launch))
            {
                continue;
            }

            const auto &base = engine_program_launch ? engine_directory : project.parent_path();
            const auto marker = engine_program_launch ? engine_directory_marker : project_directory_marker;
            const auto candidate = (base / from_utf8(path.substr(marker.size()))).lexically_normal();
            const auto root = engine_program_launch ? fs::canonical(engine_directory) : project_root;
            if (!products.contains(candidate) || !fs::is_regular_file(candidate) ||
                !artifacts::contains_path(root, fs::canonical(candidate)))
            {
                throw std::runtime_error("Missing or invalid Unreal binary product: " + utf8(candidate));
            }

            const auto size = fs::file_size(candidate);
            if (size == 0)
            {
                throw std::runtime_error("Empty Unreal binary product: " + utf8(candidate));
            }

            evidence.binaries.push_back({candidate, size});
            if (program && type == "Executable" && path == launch_path)
            {
                program_launch_verified = true;
            }
        }
    }

    if (program && !program_launch_verified)
    {
        throw std::runtime_error("The Program receipt does not identify a verified launch executable");
    }

    if (launch_path.starts_with(engine_directory_marker))
    {
        const auto candidate =
            (engine_directory / from_utf8(launch_path.substr(engine_directory_marker.size())))
                .lexically_normal();
        if (products.contains(candidate) && fs::is_regular_file(candidate) && fs::file_size(candidate) != 0 &&
            artifacts::contains_path(fs::canonical(engine_directory), fs::canonical(candidate)))
        {
            evidence.engine_launch = candidate;
        }
    }

    const auto stock_receipt = engine / "Engine/Binaries" / platform / receipt->filename();
    if (evidence.binaries.empty() && (evidence.engine_launch.empty() || !fs::is_regular_file(stock_receipt)))
    {
        throw std::runtime_error("No binary products were verified for the requested Unreal build");
    }

    std::ofstream snapshot(manifest.parent_path() / receipt_snapshot_filename, std::ios::binary);
    snapshot.exceptions(std::ios::badbit | std::ios::failbit);
    snapshot << text;
    snapshot.close();
    return evidence;
}

void write_report(const fs::path &output, const UnrealTools &tools, const fs::path &project,
                  const ResolvedBuild &build, const BuildReport &report)
{
    using artifacts::json_string;
    std::ofstream stream(output / build_report_filename, std::ios::binary);
    stream.exceptions(std::ios::badbit | std::ios::failbit);
    const auto &spec = build.specification;
    stream << "{\"project\":" << json_string(utf8(project))
           << ",\"engine_root\":" << json_string(utf8(tools.root))
           << ",\"role\":" << json_string(build::role_name(spec.role))
           << ",\"configuration\":" << json_string(build::configuration_name(spec.configuration))
           << ",\"platform\":" << json_string(build::platform_name(spec.platform));
    write_git_workspace(stream, tools.git_workspace);
    auto identity = build.identity(unreal_provider);
    if (report.evidence)
    {
        identity.target = report.evidence->target;
    }

    stream << ",\"identity\":" << artifacts::identity_json(identity);
    if (report.evidence || build.target)
    {
        stream << ",\"target\":" << json_string(report.evidence ? report.evidence->target : *build.target);
    }

    stream << ",\"command\":[" << json_string(utf8(tools.dotnet));
    for (const auto &argument : report.arguments)
    {
        stream << ',' << json_string(argument);
    }

    stream << "],\"outcome\":" << json_string(outcome_name(report.outcome));
    if (report.exit_code)
    {
        stream << ",\"exit_code\":" << *report.exit_code;
    }

    if (!report.error.empty())
    {
        stream << ",\"reason\":" << json_string(report.error);
    }

    if (report.evidence)
    {
        const auto &evidence = *report.evidence;
        stream << ",\"manifest\":" << json_string(build_manifest_filename)
               << ",\"receipt\":" << json_string(receipt_snapshot_filename)
               << ",\"source_receipt\":" << json_string(utf8(evidence.receipt));
        if (!evidence.engine_launch.empty())
        {
            stream << ",\"engine_launch\":" << json_string(utf8(evidence.engine_launch));
        }

        stream << ",\"binaries\":[";
        std::string_view separator;
        for (const auto &binary : evidence.binaries)
        {
            stream << separator << "{\"path\":" << json_string(utf8(binary.path))
                   << ",\"size\":" << binary.size << '}';
            separator = ",";
        }

        stream << ']';
    }

    stream << "}\n";
    stream.close();
}
} // namespace

std::vector<std::string> build_arguments(const UnrealTools &tools, const ResolvedBuild &build,
                                         HostTarget host, const fs::path &project, const fs::path &manifest)
{
    const auto &spec = build.specification;
    if (spec.operation != build::BuildOperation::Build ||
        build::resolve(spec.operation, {spec.role, spec.configuration, spec.platform, spec.target}, host) !=
            spec ||
        (spec.target && spec.target != build.target))
    {
        throw std::logic_error("Expected a native Unreal build specification");
    }

    if (build.target)
    {
        return {utf8(build_tool_path(tools.root)),
                *build.target,
                std::string(build_platform_name(host)),
                std::string(build::configuration_label(spec.configuration)),
                "-Project=" + utf8(project),
                work_without_makefile,
                wait_for_unreal_build,
                "-Manifest=" + utf8(manifest)};
    }

    // Preflight has always delegated selection of the project's default Editor to UAT.
    const auto ubt_args = std::string("-ubtargs=") + work_without_makefile + " " + wait_for_unreal_build +
                          " -Manifest=\"" + utf8(manifest) + "\"";
    return {utf8(tools.automation), "BuildTarget", "-target=Editor", "-project=" + utf8(project), "-notools",
            "-unattended",          "-nop4",       ubt_args};
}

engine::CompletedOperation compile(const UnrealTools &tools, const engine::BoundOperation &step,
                                   HostTarget host, const fs::path &project, const fs::path &output,
                                   const UnrealProcessContext &process)
{
    if (!step.build || (step.operation == Operation::Build && !step.build->target))
    {
        throw std::logic_error("Compilation requires a resolved Unreal build target");
    }

    if (!fs::create_directory(output))
    {
        throw std::runtime_error("Build evidence directory already exists: " + utf8(output));
    }

    const auto &build = *step.build;
    const auto source = fs::absolute(project).lexically_normal().make_preferred();
    const auto manifest = output / build_manifest_filename;
    BuildReport report{build_arguments(tools, build, host, source, manifest)};
    const auto cancelled = [&] { return process.cancelled && process.cancelled(); };
    try
    {
        report.exit_code = launch(tools.dotnet, report.arguments, process);
        if (cancelled())
        {
            throw std::runtime_error("Run cancelled");
        }
    }
    catch (const std::exception &error)
    {
        report.outcome = cancelled() ? BuildOutcome::Cancelled : BuildOutcome::Error;
        report.error = error.what();
        write_report(output, tools, source, build, report);
        throw;
    }

    if (*report.exit_code == 0)
    {
        try
        {
            report.evidence = collect_evidence(manifest, build, host, source, tools.root);
            report.outcome = BuildOutcome::Succeeded;
        }
        catch (const std::runtime_error &error)
        {
            report.outcome = BuildOutcome::EvidenceUnavailable;
            report.error = error.what();
        }
    }
    else
    {
        report.outcome = BuildOutcome::Failed;
    }

    write_report(output, tools, source, build, report);

    engine::CompletedOperation completed{*report.exit_code, {}, report.error};
    if (report.evidence)
    {
        completed.product = engine::BuildEvidence{output / receipt_snapshot_filename};
    }

    return completed;
}
} // namespace dh::unreal_detail
