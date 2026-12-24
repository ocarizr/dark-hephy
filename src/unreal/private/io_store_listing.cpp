#include "staged_package_paths.hpp"
#include <array>
#include <charconv>
#include <unreal/package_evidence.hpp>

namespace
{
using dh::ErrorCode;
using dh::Result;
using dh::content::fold_ascii_case;

using dh::unreal_detail::normalize_path;
using dh::unreal_detail::safe_relative_entry;
using dh::unreal_detail::staged_mount;
using dh::unreal_detail::staged_package_id;

Result<std::uint64_t> listing_number(std::string_view text)
{
    std::uint64_t value{};
    const auto end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    if (result.ec != std::errc{} || result.ptr != end)
    {
        return Result<std::uint64_t>::failure(
            {ErrorCode::DependencyFailure, "Invalid IoStore listing number"});
    }

    return Result<std::uint64_t>::success(value);
}

bool listing_hex(std::string_view text, size_t size)
{
    return text.size() == size && text.find_first_not_of("0123456789ABCDEFabcdef") == text.npos;
}

std::string_view next_listing_row(std::string_view &input)
{
    const auto end = input.find('\n');
    auto row = input.substr(0, end);
    input.remove_prefix(end == input.npos ? input.size() : end + 1);
    if (row.ends_with('\r'))
    {
        row.remove_suffix(1);
    }

    return row;
}

struct IoStoreRow
{
    std::string_view order, chunk, package_hash, package_name, filename, container;
    std::string_view offset, disk_offset, size, compressed, hash, type;
    std::string_view delivery, partition, partition_offset;
};

Result<IoStoreRow> io_store_row(std::string_view row)
{
    std::array<std::string_view, 19> fields;
    // UnrealPak writes unescaped fields with this exact delimiter.
    for (size_t i = 0; i < fields.size(); ++i)
    {
        const auto next = row.find(", ");
        if ((next == row.npos) != (i + 1 == fields.size()))
        {
            return Result<IoStoreRow>::failure(
                {ErrorCode::DependencyFailure, "Malformed IoStore listing row"});
        }

        fields[i] = row.substr(0, next);
        row.remove_prefix(next == row.npos ? row.size() : next + 2);
    }

    const auto &[order, chunk, package_hash, package_name, filename, container, offset, disk_offset, size,
                 compressed, hash, type, class_name, pak_chunk, platform, install, delivery, partition,
                 partition_offset] = fields;
    return Result<IoStoreRow>::success(IoStoreRow{order, chunk, package_hash, package_name, filename,
                                                  container, offset, disk_offset, size, compressed, hash,
                                                  type, delivery, partition, partition_offset});
}

bool valid_io_store_id(const IoStoreRow &row)
{
    constexpr std::array chunk_types{"Invalid",           "ExportBundleData",     "BulkData",
                                     "OptionalBulkData",  "MemoryMappedBulkData", "ScriptObjects",
                                     "ContainerHeader",   "ExternalFile",         "ShaderCodeLibrary",
                                     "ShaderCode",        "PackageStoreEntry",    "DerivedData",
                                     "EditorDerivedData", "PackageResource"};
    constexpr std::string_view hex = "0123456789abcdef";
    const auto type_id = std::ranges::find(chunk_types, row.type) - chunk_types.begin();
    return listing_hex(row.chunk, 24) && row.package_hash.starts_with("0x") && row.package_hash.size() >= 3 &&
           row.package_hash.size() <= 18 &&
           listing_hex(row.package_hash.substr(2), row.package_hash.size() - 2) &&
           row.hash.starts_with("0x") && listing_hex(row.hash.substr(2), 40) && type_id > 0 &&
           static_cast<size_t>(type_id) < chunk_types.size() &&
           row.chunk.substr(22) == std::string{"0"} + hex[static_cast<size_t>(type_id)];
}

Result<std::uint64_t> verify_io_store_chunk(const IoStoreRow &row, std::string_view container,
                                            std::span<const std::uint64_t> partitions,
                                            std::set<std::string> &chunks)
{
    auto partition = listing_number(row.partition);
    auto start = listing_number(row.partition_offset);
    auto length = listing_number(row.compressed);
    auto order = listing_number(row.order);
    for (auto *field : {&partition, &start, &length, &order})
    {
        if (auto *error = field->error_if())
        {
            return Result<std::uint64_t>::failure(std::move(*error));
        }
    }

    const auto conflict = [] {
        return Result<std::uint64_t>::failure(
            {ErrorCode::DependencyFailure, "Conflicting or unsupported IoStore listing row"});
    };
    if (row.container != container)
    {
        return conflict();
    }

    const auto index = *partition.value_if();
    if (*order.value_if() != chunks.size() || !valid_io_store_id(row) || row.delivery != "Installed" ||
        index >= partitions.size() || *start.value_if() > partitions[index] ||
        *length.value_if() > partitions[index] - *start.value_if())
    {
        return conflict();
    }

    auto disk_offset = listing_number(row.disk_offset);
    if (auto *error = disk_offset.error_if())
    {
        return Result<std::uint64_t>::failure(std::move(*error));
    }

    if (*disk_offset.value_if() < *start.value_if() || !chunks.emplace(row.chunk).second)
    {
        return conflict();
    }

    auto offset = listing_number(row.offset);
    if (auto *error = offset.error_if())
    {
        return Result<std::uint64_t>::failure(std::move(*error));
    }

    return length;
}

bool unnamed_io_store_chunk(const IoStoreRow &row)
{
    return row.filename.size() == row.type.size() + 2 && row.filename.starts_with('<') &&
           row.filename.ends_with('>') && row.filename.substr(1, row.type.size()) == row.type;
}

Result<void> record_io_store_export(const IoStoreRow &row, std::string_view path, std::string_view project,
                                    std::map<std::string, dh::PakPackage> &packages)
{
    const auto dot = path.rfind('.');
    auto package = staged_package_id(path.substr(staged_mount.size(), dot - staged_mount.size()), project);
    if (auto *error = package.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &id = *package.value_if();
    std::string raw_package_id;
    for (size_t end = 16; end > 0; end -= 2)
    {
        raw_package_id += row.chunk.substr(end - 2, 2);
    }

    const auto significant = raw_package_id.find_first_not_of('0');
    const auto conflict = [&] {
        return Result<void>::failure({ErrorCode::DependencyFailure, "Conflicting IoStore package: " + id});
    };
    if (significant == raw_package_id.npos ||
        fold_ascii_case(row.package_hash.substr(2)) != fold_ascii_case(raw_package_id.substr(significant)))
    {
        return conflict();
    }

    if (!row.package_name.empty())
    {
        auto declared = dh::package_id(row.package_name);
        if (auto *error = declared.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (*declared.value_if() != id)
        {
            return conflict();
        }
    }

    if (!packages.emplace(id, dh::PakPackage{std::string(row.filename), path.ends_with(".umap")}).second)
    {
        return conflict();
    }

    return Result<void>::success();
}

Result<bool> verify_io_store_path(const IoStoreRow &row, std::string_view path, bool global,
                                  bool &has_metadata)
{
    const bool unnamed = unnamed_io_store_chunk(row);
    if (!unnamed &&
        (!path.starts_with(staged_mount) || !safe_relative_entry(path.substr(staged_mount.size()))))
    {
        return Result<bool>::failure(
            {ErrorCode::DependencyFailure, "Unsafe IoStore entry: " + std::string(row.filename)});
    }

    if (row.type == "ScriptObjects" || row.type == "ContainerHeader")
    {
        if (has_metadata || (row.type == "ScriptObjects") != global || !unnamed)
        {
            return Result<bool>::failure(
                {ErrorCode::DependencyFailure, "Conflicting IoStore metadata chunk"});
        }

        has_metadata = true;
    }

    const bool package = path.ends_with(".umap") || path.ends_with(".uasset");
    if (row.type != "ExportBundleData" && package)
    {
        return Result<bool>::failure(
            {ErrorCode::DependencyFailure, "IoStore package filename has an incompatible chunk type"});
    }

    return Result<bool>::success(package);
}

Result<void> record_io_store_row(const IoStoreRow &row, std::string_view container,
                                 std::span<const std::uint64_t> partitions, std::set<std::string> &chunks,
                                 std::string_view project, bool global, bool &has_metadata,
                                 std::map<std::string, dh::PakPackage> &packages)
{
    auto length = verify_io_store_chunk(row, container, partitions, chunks);
    if (auto *error = length.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto data_size = listing_number(row.size);
    if (auto *error = data_size.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto path = fold_ascii_case(normalize_path(row.filename));
    auto package = verify_io_store_path(row, path, global, has_metadata);
    if (auto *error = package.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (row.type != "ExportBundleData")
    {
        return Result<void>::success();
    }

    if (global || *data_size.value_if() == 0 || *length.value_if() == 0 || !*package.value_if())
    {
        return Result<void>::failure(
            {ErrorCode::DependencyFailure, "Missing or unsupported IoStore package filename"});
    }

    return record_io_store_export(row, path, project, packages);
}

} // namespace

namespace dh
{
Result<std::map<std::string, PakPackage>> parse_io_store_listing(std::string_view csv,
                                                                 std::string_view project,
                                                                 std::string_view container,
                                                                 std::uint32_t chunk_count,
                                                                 std::span<const std::uint64_t> partitions)
{
    if (chunk_count == 0 || !csv.ends_with('\n') || next_listing_row(csv) != io_store_listing_header)
    {
        return Result<std::map<std::string, PakPackage>>::failure(
            {ErrorCode::DependencyFailure, "Invalid IoStore listing header"});
    }

    std::set<std::string> chunks;
    std::map<std::string, PakPackage> packages;
    const auto project_name = fold_ascii_case(project);
    const bool global = fold_ascii_case(container) == "global";
    bool has_metadata = false;
    while (!csv.empty())
    {
        auto parsed = io_store_row(next_listing_row(csv));
        if (auto *error = parsed.error_if())
        {
            return Result<std::map<std::string, PakPackage>>::failure(std::move(*error));
        }

        auto verified = record_io_store_row(*parsed.value_if(), container, partitions, chunks, project_name,
                                            global, has_metadata, packages);
        if (auto *error = verified.error_if())
        {
            return Result<std::map<std::string, PakPackage>>::failure(std::move(*error));
        }
    }

    if (chunks.size() != chunk_count || !has_metadata)
    {
        return Result<std::map<std::string, PakPackage>>::failure(
            {ErrorCode::DependencyFailure, "Incomplete IoStore listing"});
    }

    return Result<std::map<std::string, PakPackage>>::success(std::move(packages));
}

} // namespace dh
