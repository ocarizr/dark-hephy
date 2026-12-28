#include "build_evidence.hpp"
#include "target_metadata.hpp"
#include <algorithm>
#include <platform_contracts/bounded_metadata.hpp>
#include <platform_contracts/paths.hpp>
#include <set>

namespace dh::unreal_detail
{
namespace
{
namespace metadata = unreal_target_metadata;
using namespace std::string_view_literals;

constexpr auto project_directory_marker = "$(ProjectDir)/"sv;
constexpr auto engine_directory_marker = "$(EngineDir)/"sv;

Result<std::string> manifest_text(const fs::path &manifest)
{
    auto read = platform::read_metadata(manifest, "Unreal metadata");
    if (auto *error = read.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto &text = *read.value_if();
    constexpr auto utf16le_bom = "\xff\xfe"sv;
    if (!text.starts_with(utf16le_bom))
    {
        return read;
    }

    if (text.size() % 2 != 0)
    {
        return Result<std::string>::failure(
            {ErrorCode::DependencyFailure, "Invalid UTF-16 Unreal build manifest"});
    }

    std::u16string wide;
    for (size_t index = utf16le_bom.size(); index < text.size(); index += 2)
    {
        const auto low = static_cast<unsigned char>(text[index]);
        const auto high = static_cast<unsigned char>(text[index + 1]);
        wide += static_cast<char16_t>(low | (high << 8));
    }

    fs::path decoded;
    try
    {
        decoded = fs::path(wide);
    }
    catch (const fs::filesystem_error &error)
    {
        return Result<std::string>::failure(
            {ErrorCode::IoFailure, "Invalid UTF-16 Unreal build manifest: " + error.code().message()});
    }

    return platform::path_to_utf8(decoded);
}

Result<std::string> xml_path(std::string_view value)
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
            return Result<std::string>::failure(
                {ErrorCode::DependencyFailure, "Invalid path in Unreal build manifest"});
        }

        decoded += match->second;
        value.remove_prefix(match->first.size());
    }

    return Result<std::string>::success(std::move(decoded));
}

Result<std::set<fs::path>> manifest_products(const fs::path &manifest)
{
    auto read = manifest_text(manifest);
    if (auto *error = read.error_if())
    {
        return Result<std::set<fs::path>>::failure(std::move(*error));
    }

    const auto &text = *read.value_if();
    constexpr auto products_tag = "<BuildProducts>"sv;
    constexpr auto product_tag = "<string>"sv;
    constexpr auto end_tag = "</string>"sv;
    const auto start = text.find(products_tag);
    const auto end = text.find("</BuildProducts>", start);
    if (start == text.npos || end == text.npos)
    {
        return Result<std::set<fs::path>>::failure(
            {ErrorCode::DependencyFailure, "The Unreal build manifest has no build products"});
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
            return Result<std::set<fs::path>>::failure(
                {ErrorCode::DependencyFailure, "Invalid product entry in Unreal build manifest"});
        }

        const auto entry = offset + product_tag.size();
        auto decoded = xml_path(contents.substr(entry, close - entry));
        if (auto *error = decoded.error_if())
        {
            return Result<std::set<fs::path>>::failure(std::move(*error));
        }

        auto path = platform::path_from_utf8(*decoded.value_if());
        if (auto *error = path.error_if())
        {
            return Result<std::set<fs::path>>::failure(std::move(*error));
        }

        if (!path.value_if()->is_absolute())
        {
            return Result<std::set<fs::path>>::failure(
                {ErrorCode::DependencyFailure, "Unreal build product path must be absolute"});
        }

        products.insert(path.value_if()->lexically_normal());
        offset = contents.find_first_not_of(" \r\n\t", close + end_tag.size());
    }

    return Result<std::set<fs::path>>::success(std::move(products));
}

std::string_view field(const metadata::Fields &fields, std::string_view key)
{
    return metadata::json_string(fields, key).value_or("");
}

Result<fs::path> manifest_receipt(const std::set<fs::path> &products, std::string_view platform,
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
        return Result<fs::path>::failure(
            {ErrorCode::DependencyFailure, "Expected one target receipt in the Unreal build manifest"});
    }

    const auto receipt_root = receipt->parent_path() == directory ? project.parent_path() : engine_directory;
    std::error_code status;
    const auto canonical_receipt = fs::canonical(*receipt, status);
    if (status)
    {
        return Result<fs::path>::failure(
            {ErrorCode::IoFailure, "Cannot resolve Unreal build receipt: " + status.message()});
    }

    const auto canonical_directory = fs::canonical(receipt->parent_path(), status);
    if (status)
    {
        return Result<fs::path>::failure(
            {ErrorCode::IoFailure, "Cannot resolve Unreal receipt binaries directory: " + status.message()});
    }

    const auto canonical_root = fs::canonical(receipt_root, status);
    if (status)
    {
        return Result<fs::path>::failure(
            {ErrorCode::IoFailure, "Cannot resolve Unreal receipt root: " + status.message()});
    }

    if (canonical_receipt.parent_path() != canonical_directory ||
        !artifacts::contains_path(canonical_root, canonical_receipt))
    {
        return Result<fs::path>::failure(
            {ErrorCode::DependencyFailure, "The Unreal build receipt is outside its binaries directory"});
    }

    return Result<fs::path>::success(*receipt);
}

Result<void> validate_receipt(const metadata::Fields &fields, const fs::path &receipt,
                              const fs::path &project, const ResolvedBuild &build, std::string_view platform,
                              std::string_view name)
{
    auto declared = dh::platform::path_from_utf8(field(fields, "Project"));
    if (auto *error = declared.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    constexpr auto mismatch = "The Unreal build receipt does not match the requested project or variant";
    std::error_code status;
    const bool same = fs::equivalent(receipt.parent_path() / *declared.value_if(), project, status);
    if (status && status != std::errc::no_such_file_or_directory)
    {
        return Result<void>::failure({ErrorCode::IoFailure, std::string(mismatch) + ": " + status.message()});
    }

    if (name.empty() || (build.target && name != *build.target) || !same ||
        metadata::role(field(fields, "TargetType")) != build.specification.role ||
        metadata::configuration(field(fields, "Configuration")) != build.specification.configuration ||
        field(fields, "Platform") != platform)
    {
        return Result<void>::failure({ErrorCode::DependencyFailure, mismatch});
    }

    const auto architecture = field(fields, "Architecture");
    if (architecture.empty())
    {
        return Result<void>::success();
    }

    auto native = build::native_architecture(build.specification.platform);
    if (auto *error = native.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto expected = build::architecture_name(*native.value_if());
    if (auto *error = expected.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return architecture == *expected.value_if()
               ? Result<void>::success()
               : Result<void>::failure({ErrorCode::DependencyFailure, mismatch});
}

Result<std::optional<std::uintmax_t>> product_size(const fs::path &candidate, const fs::path &root,
                                                   const std::set<fs::path> &products)
{
    std::error_code status;
    if (!products.contains(candidate) || !fs::is_regular_file(candidate, status))
    {
        if (status && status != std::errc::no_such_file_or_directory)
        {
            return Result<std::optional<std::uintmax_t>>::failure(
                {ErrorCode::IoFailure, "Cannot inspect Unreal binary product: " + status.message()});
        }

        return Result<std::optional<std::uintmax_t>>::success(std::nullopt);
    }

    const auto canonical = fs::canonical(candidate, status);
    if (status)
    {
        return Result<std::optional<std::uintmax_t>>::failure(
            {ErrorCode::IoFailure, "Cannot resolve Unreal binary product: " + status.message()});
    }

    if (!artifacts::contains_path(root, canonical))
    {
        return Result<std::optional<std::uintmax_t>>::success(std::nullopt);
    }

    const auto size = fs::file_size(candidate, status);
    if (status)
    {
        return Result<std::optional<std::uintmax_t>>::failure(
            {ErrorCode::IoFailure, "Cannot measure Unreal binary product: " + status.message()});
    }

    return Result<std::optional<std::uintmax_t>>::success(size);
}

Result<BinaryProduct> verify_binary_product(const fs::path &candidate, const fs::path &root,
                                            const std::set<fs::path> &products)
{
    auto size = product_size(candidate, root, products);
    if (auto *error = size.error_if())
    {
        return Result<BinaryProduct>::failure(std::move(*error));
    }

    const auto &bytes = *size.value_if();
    if (!bytes || *bytes == 0)
    {
        const auto name = platform::path_to_utf8(candidate);
        const auto reason =
            bytes ? "Empty Unreal binary product: " : "Missing or invalid Unreal binary product: ";
        return Result<BinaryProduct>::failure(
            {ErrorCode::DependencyFailure, reason + (name ? *name.value_if() : std::string("path"))});
    }

    return Result<BinaryProduct>::success(BinaryProduct{candidate, *bytes});
}

bool is_program_executable(bool program, std::string_view type, std::string_view path,
                           std::string_view launch_path)
{
    return program && type == "Executable" && path == launch_path;
}

Result<bool> collect_binary(BuildEvidence &evidence, const metadata::Fields &product,
                            const std::set<fs::path> &products, const fs::path &project_root,
                            const fs::path &project, const fs::path &engine_directory,
                            std::string_view launch_path, bool program)
{
    const auto type = field(product, "Type");
    const auto path = field(product, "Path");
    const bool program_executable = is_program_executable(program, type, path, launch_path);
    const bool engine_program_launch = program_executable && path.starts_with(engine_directory_marker);
    if ((type != "Executable" && type != "DynamicLibrary" && type != "StaticLibrary") ||
        (!path.starts_with(project_directory_marker) && !engine_program_launch))
    {
        return Result<bool>::success(false);
    }

    const auto &base = engine_program_launch ? engine_directory : project.parent_path();
    const auto marker = engine_program_launch ? engine_directory_marker : project_directory_marker;
    auto relative = platform::path_from_utf8(path.substr(marker.size()));
    if (auto *error = relative.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto candidate = (base / *relative.value_if()).lexically_normal();
    std::error_code status;
    const auto root = engine_program_launch ? fs::canonical(engine_directory, status) : project_root;
    if (status)
    {
        return Result<bool>::failure(
            {ErrorCode::IoFailure, "Cannot resolve Unreal engine binary root: " + status.message()});
    }

    auto binary = verify_binary_product(candidate, root, products);
    if (auto *error = binary.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    evidence.binaries.push_back(std::move(*binary.value_if()));
    return Result<bool>::success(program_executable);
}

Result<void> collect_binaries(BuildEvidence &evidence, const metadata::Fields &fields,
                              const std::set<fs::path> &products, const fs::path &project,
                              const fs::path &engine_directory, std::string_view launch_path, bool program)
{
    std::error_code status;
    const auto project_root = fs::canonical(project.parent_path(), status);
    if (status)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Cannot resolve Unreal project binary root: " + status.message()});
    }

    bool program_launch_verified = false;
    const auto entries = fields.find("BuildProducts");
    if (entries != fields.end())
    {
        auto parsed = metadata::json_objects(entries->second);
        if (auto *error = parsed.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        for (const auto &product : *parsed.value_if())
        {
            auto recorded = collect_binary(evidence, product, products, project_root, project,
                                           engine_directory, launch_path, program);
            if (auto *error = recorded.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            program_launch_verified |= *recorded.value_if();
        }
    }

    if (program && !program_launch_verified)
    {
        return Result<void>::failure({ErrorCode::DependencyFailure,
                                      "The Program receipt does not identify a verified launch executable"});
    }

    return Result<void>::success();
}

Result<fs::path> verified_engine_launch(std::string_view launch, const fs::path &engine_directory,
                                        const std::set<fs::path> &products)
{
    if (!launch.starts_with(engine_directory_marker))
    {
        return Result<fs::path>::success();
    }

    auto relative = platform::path_from_utf8(launch.substr(engine_directory_marker.size()));
    if (auto *error = relative.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    const auto candidate = (engine_directory / *relative.value_if()).lexically_normal();
    if (!products.contains(candidate))
    {
        return Result<fs::path>::success();
    }

    std::error_code status;
    const auto root = fs::canonical(engine_directory, status);
    if (status)
    {
        return Result<fs::path>::failure(
            {ErrorCode::IoFailure, "Cannot resolve Unreal engine launch root: " + status.message()});
    }

    auto size = product_size(candidate, root, products);
    if (auto *error = size.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    return Result<fs::path>::success(size.value_if()->value_or(0) != 0 ? candidate : fs::path{});
}

Result<void> require_build_binaries(const BuildEvidence &evidence, const fs::path &stock_receipt)
{
    if (!evidence.binaries.empty())
    {
        return Result<void>::success();
    }

    if (!evidence.engine_launch.empty())
    {
        auto stock = unreal_regular_file(stock_receipt);
        if (auto *error = stock.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (*stock.value_if())
        {
            return Result<void>::success();
        }
    }

    return Result<void>::failure(
        {ErrorCode::DependencyFailure, "No binary products were verified for the requested Unreal build"});
}

} // namespace

Result<BuildEvidence> collect_build_evidence(const fs::path &manifest, const ResolvedBuild &build,
                                             HostTarget host, const fs::path &project, const fs::path &engine)
{
    auto observed = manifest_products(manifest);
    if (auto *error = observed.error_if())
    {
        return Result<BuildEvidence>::failure(std::move(*error));
    }

    const auto &products = *observed.value_if();
    const auto platform = build_platform_name(host);
    const auto engine_directory = engine / "Engine";
    const bool program = build.specification.role == build::BuildRole::Program;
    auto selected = manifest_receipt(products, platform, project, engine_directory, program);
    if (auto *error = selected.error_if())
    {
        return Result<BuildEvidence>::failure(std::move(*error));
    }

    const auto &receipt = *selected.value_if();
    auto text = dh::platform::read_metadata(receipt, "Unreal metadata");
    if (auto *error = text.error_if())
    {
        return Result<BuildEvidence>::failure(std::move(*error));
    }

    auto parsed = metadata::json_fields(*text.value_if());
    if (auto *error = parsed.error_if())
    {
        return Result<BuildEvidence>::failure(std::move(*error));
    }

    const auto &fields = *parsed.value_if();
    const auto name = field(fields, "TargetName");
    auto validated = validate_receipt(fields, receipt, project, build, platform, name);
    if (auto *error = validated.error_if())
    {
        return Result<BuildEvidence>::failure(std::move(*error));
    }

    BuildEvidence evidence{std::string(name), receipt, {}, {}};
    const auto launch_path = field(fields, "Launch");
    auto recorded =
        collect_binaries(evidence, fields, products, project, engine_directory, launch_path, program);
    if (auto *error = recorded.error_if())
    {
        return Result<BuildEvidence>::failure(std::move(*error));
    }

    auto engine_launch = verified_engine_launch(launch_path, engine_directory, products);
    if (auto *error = engine_launch.error_if())
    {
        return Result<BuildEvidence>::failure(std::move(*error));
    }

    evidence.engine_launch = std::move(*engine_launch.value_if());
    auto verified =
        require_build_binaries(evidence, engine_directory / "Binaries" / platform / receipt.filename());
    if (auto *error = verified.error_if())
    {
        return Result<BuildEvidence>::failure(std::move(*error));
    }

    auto saved = write_evidence(manifest.parent_path() / receipt_snapshot_filename, *text.value_if());
    if (auto *error = saved.error_if())
    {
        return Result<BuildEvidence>::failure(std::move(*error));
    }

    return Result<BuildEvidence>::success(std::move(evidence));
}
} // namespace dh::unreal_detail
