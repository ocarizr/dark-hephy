#include "build_evidence.hpp"
#include "target_metadata.hpp"
#include <algorithm>
#include <fstream>
#include <platform_contracts/legacy/paths.hpp>
#include <result/throwing_boundary.hpp>
#include <set>
#include <stdexcept>

namespace dh::unreal_detail
{
namespace
{
namespace metadata = unreal_target_metadata;
using namespace std::string_view_literals;

constexpr auto project_directory_marker = "$(ProjectDir)/"sv;
constexpr auto engine_directory_marker = "$(EngineDir)/"sv;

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

fs::path manifest_receipt(const std::set<fs::path> &products, std::string_view platform,
                          const fs::path &project, const fs::path &engine_directory, bool program)
{
    const auto directory = project.parent_path() / "Binaries" / std::string(platform);
    const auto engine_binaries = engine_directory / "Binaries" / std::string(platform);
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

    return *receipt;
}

void validate_receipt(const metadata::Fields &fields, const fs::path &receipt, const fs::path &project,
                      const ResolvedBuild &build, std::string_view platform, std::string_view name)
{
    const auto architecture = field(fields, "Architecture");
    const auto receipt_project = receipt.parent_path() / from_utf8(field(fields, "Project"));
    if (name.empty() || (build.target && name != *build.target) ||
        metadata::role(field(fields, "TargetType")) != build.specification.role ||
        metadata::configuration(field(fields, "Configuration")) != build.specification.configuration ||
        field(fields, "Platform") != platform ||
        (!architecture.empty() &&
         architecture != dh::legacy::value_or_throw(build::architecture_name(dh::legacy::value_or_throw(
                             build::native_architecture(build.specification.platform))))) ||
        !fs::equivalent(receipt_project, project))
    {
        throw std::runtime_error("The Unreal build receipt does not match the requested project or variant");
    }
}

BinaryProduct require_binary(const fs::path &candidate, const fs::path &root,
                             const std::set<fs::path> &products)
{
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

    return {candidate, size};
}

bool collect_binary(BuildEvidence &evidence, const metadata::Fields &product,
                    const std::set<fs::path> &products, const fs::path &project_root, const fs::path &project,
                    const fs::path &engine_directory, std::string_view launch_path, bool program)
{
    const auto type = field(product, "Type");
    const auto path = field(product, "Path");
    const bool engine_program_launch =
        program && type == "Executable" && path == launch_path && path.starts_with(engine_directory_marker);
    if ((type != "Executable" && type != "DynamicLibrary" && type != "StaticLibrary") ||
        (!path.starts_with(project_directory_marker) && !engine_program_launch))
    {
        return false;
    }

    const auto &base = engine_program_launch ? engine_directory : project.parent_path();
    const auto marker = engine_program_launch ? engine_directory_marker : project_directory_marker;
    const auto candidate = (base / from_utf8(path.substr(marker.size()))).lexically_normal();
    const auto root = engine_program_launch ? fs::canonical(engine_directory) : project_root;
    evidence.binaries.push_back(require_binary(candidate, root, products));
    return program && type == "Executable" && path == launch_path;
}

void collect_binaries(BuildEvidence &evidence, const metadata::Fields &fields,
                      const std::set<fs::path> &products, const fs::path &project,
                      const fs::path &engine_directory, std::string_view launch_path, bool program)
{
    const auto project_root = fs::canonical(project.parent_path());
    bool program_launch_verified = false;
    const auto entries = fields.find("BuildProducts");
    if (entries != fields.end())
    {
        for (const auto &product : dh::legacy::metadata_or_throw(metadata::json_objects(entries->second)))
        {
            program_launch_verified = collect_binary(evidence, product, products, project_root, project,
                                                     engine_directory, launch_path, program) ||
                                      program_launch_verified;
        }
    }

    if (program && !program_launch_verified)
    {
        throw std::runtime_error("The Program receipt does not identify a verified launch executable");
    }
}

} // namespace

BuildEvidence collect_build_evidence(const fs::path &manifest, const ResolvedBuild &build, HostTarget host,
                                     const fs::path &project, const fs::path &engine)
{
    const auto products = manifest_products(manifest);
    const auto platform = build_platform_name(host);
    const auto engine_directory = engine / "Engine";
    const bool program = build.specification.role == build::BuildRole::Program;
    const auto receipt = manifest_receipt(products, platform, project, engine_directory, program);
    const auto text = metadata::read(receipt);
    const auto fields = dh::legacy::metadata_or_throw(metadata::json_fields(text));
    const auto name = field(fields, "TargetName");
    validate_receipt(fields, receipt, project, build, platform, name);
    BuildEvidence evidence{std::string(name), receipt, {}, {}};
    const auto launch_path = field(fields, "Launch");
    collect_binaries(evidence, fields, products, project, engine_directory, launch_path, program);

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

    const auto stock_receipt = engine / "Engine/Binaries" / platform / receipt.filename();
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
} // namespace dh::unreal_detail
