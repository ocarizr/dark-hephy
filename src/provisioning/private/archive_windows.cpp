#include "setup_internals.hpp"
#include <algorithm>
#include <array>
#include <artifacts/publication_compatibility.hpp>
#include <fstream>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/publication_paths.hpp>
#include <set>
#include <span>
#include <vector>

namespace dh::provisioning::detail
{
namespace fs = std::filesystem;

namespace
{
constexpr size_t block_size = 512;
constexpr size_t name_length = 100;
constexpr size_t size_offset = 124;
constexpr size_t size_length = 12;
constexpr size_t type_offset = 156;
constexpr size_t format_offset = 257;
constexpr size_t prefix_offset = 345;
constexpr size_t prefix_length = 155;
constexpr size_t copy_buffer_bytes = 64 * 1024;
constexpr size_t max_entries = 100'000;
constexpr std::uint64_t max_bytes = 8ULL * 1024 * 1024 * 1024;
using Block = std::array<char, block_size>;

dh::Error invalid_archive(std::string_view reason)
{
    return {ErrorCode::DependencyFailure, "Invalid managed USTAR archive. " + std::string(reason)};
}

Result<void> checkpoint(const Cancellation &stop)
{
    if (stop && stop())
    {
        return Result<void>::failure({ErrorCode::Cancelled, cancellation_reason});
    }

    return Result<void>::success();
}

std::string_view field(const Block &header, size_t start, size_t length)
{
    const std::string_view bytes(header.data() + start, length);
    return bytes.substr(0, bytes.find('\0'));
}

Result<std::uint64_t> octal(std::string_view text)
{
    const auto first = text.find_first_not_of(' ');
    if (first == std::string_view::npos)
    {
        return Result<std::uint64_t>::failure(invalid_archive("Missing numeric header field"));
    }

    text.remove_prefix(first);
    std::uint64_t number = 0;
    while (!text.empty())
    {
        const auto digit = text.front();
        if (digit == ' ')
        {
            if (text.find_first_not_of(' ') != std::string_view::npos)
            {
                return Result<std::uint64_t>::failure(
                    invalid_archive("Invalid padding in octal header field"));
            }

            break;
        }

        if (digit < '0' || digit > '7' || number > (max_bytes >> 3))
        {
            return Result<std::uint64_t>::failure(invalid_archive("Unsupported octal header field"));
        }

        number = (number << 3) + static_cast<unsigned>(digit - '0');
        text.remove_prefix(1);
    }

    return Result<std::uint64_t>::success(number);
}

Result<void> read(std::istream &archive, std::span<char> bytes)
{
    if (!archive.read(bytes.data(), static_cast<std::streamsize>(bytes.size())))
    {
        return Result<void>::failure(invalid_archive("Truncated data"));
    }

    return Result<void>::success();
}

bool padding(const Block &block)
{
    return std::ranges::all_of(block, [](char byte) { return byte == 0; });
}

Result<void> check_header(const Block &header)
{
    constexpr size_t checksum_offset = 148;
    constexpr size_t checksum_length = 8;
    unsigned checksum = 0;
    for (size_t i = 0; i < header.size(); ++i)
    {
        checksum += i >= checksum_offset && i < checksum_offset + checksum_length
                        ? static_cast<unsigned char>(' ')
                        : static_cast<unsigned char>(header[i]);
    }

    auto declared = octal(field(header, checksum_offset, checksum_length));
    if (auto *error = declared.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (checksum != *declared.value_if() ||
        std::string_view(header.data() + format_offset, 8) != std::string_view("ustar\0"
                                                                               "00",
                                                                               8))
    {
        return Result<void>::failure(invalid_archive("Unsupported header or header checksum mismatch"));
    }

    return Result<void>::success();
}

struct FileNameLess
{
    bool operator()(const fs::path &left, const fs::path &right) const
    {
        return platform::host_path_less(left, right);
    }
};

using Entries = std::map<fs::path, bool, FileNameLess>;

Result<void> register_prefix(Entries &entries, const fs::path &path, bool needs_directory,
                             const fs::path &destination)
{
    const auto [position, inserted] = entries.try_emplace(path, needs_directory);
    if ((!inserted && (!needs_directory || !position->second || position->first != path)) ||
        entries.size() > max_entries)
    {
        return Result<void>::failure(invalid_archive("Conflicting path or too many entries"));
    }

    if (inserted && !destination.empty() && needs_directory)
    {
        std::error_code status;
        if (!fs::create_directory(destination / path, status))
        {
            return status ? Result<void>::failure({ErrorCode::IoFailure,
                                                   "Cannot extract archive directory: " + status.message()})
                          : Result<void>::failure(invalid_archive("Directory aliases an existing path"));
        }
    }

    return Result<void>::success();
}

Result<fs::path> archive_component(std::string_view component)
{
    // CPP-11 Artifacts owns the path component validator.
    try
    {
        artifacts::validate_path_component(component);
    }
    catch (const std::invalid_argument &error)
    {
        return Result<fs::path>::failure(invalid_archive(error.what()));
    }

    if (component.find('~') != component.npos)
    {
        return Result<fs::path>::failure(invalid_archive("Filename aliases are unsupported"));
    }

    return platform::path_from_utf8(component);
}

Result<fs::path> register_entry(Entries &entries, std::string_view name, bool directory,
                                const fs::path &destination)
{
    if (directory && name.ends_with('/'))
    {
        name.remove_suffix(1);
    }

    fs::path path;
    while (!name.empty())
    {
        const auto split = name.find('/');
        auto component = archive_component(name.substr(0, split));
        if (auto *error = component.error_if())
        {
            return Result<fs::path>::failure(std::move(*error));
        }

        path /= *component.value_if();
        if (artifacts::contains_path(fs::path(receipt_filename), path))
        {
            return Result<fs::path>::failure(
                invalid_archive("Path uses the reserved preparation receipt name"));
        }

        const bool needs_directory = directory || split != std::string_view::npos;
        auto prefix = register_prefix(entries, path, needs_directory, destination);
        if (auto *error = prefix.error_if())
        {
            return Result<fs::path>::failure(std::move(*error));
        }

        if (split == std::string_view::npos)
        {
            return Result<fs::path>::success(std::move(path));
        }

        name.remove_prefix(split + 1);
    }

    return Result<fs::path>::failure(invalid_archive("Empty path component"));
}

Result<void> unpack_bytes(std::istream &archive, std::ofstream &output, std::uint64_t size,
                          const Cancellation &stop)
{
    std::vector<char> buffer(copy_buffer_bytes);
    while (size)
    {
        auto permitted = checkpoint(stop);
        if (!permitted)
        {
            return permitted;
        }

        const auto count = static_cast<size_t>(std::min<std::uint64_t>(size, buffer.size()));
        auto bytes = read(archive, std::span(buffer).first(count));
        if (!bytes)
        {
            return bytes;
        }

        if (output.is_open() && !output.write(buffer.data(), static_cast<std::streamsize>(count)))
        {
            return Result<void>::failure({ErrorCode::IoFailure, "Cannot write extracted file"});
        }

        size -= count;
    }

    return Result<void>::success();
}

Result<void> unpack_file(std::istream &archive, const fs::path &path, std::uint64_t size,
                         const Cancellation &stop)
{
    std::ofstream output;
    if (path.empty())
    {
        return unpack_bytes(archive, output, size, stop);
    }

    std::error_code status;
    const auto target = fs::symlink_status(path, status);
    if (status && status != std::errc::no_such_file_or_directory)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Cannot inspect extracted file: " + status.message()});
    }

    if (fs::exists(target))
    {
        return Result<void>::failure(invalid_archive("File aliases an existing path"));
    }

    output.open(path, std::ios::binary);
    if (!output)
    {
        return Result<void>::failure({ErrorCode::IoFailure, "Cannot create extracted file"});
    }

    auto copied = unpack_bytes(archive, output, size, stop);
    output.close();
    if (copied && output)
    {
        return copied;
    }

    auto error = copied ? dh::Error{ErrorCode::IoFailure, "Cannot close extracted file"}
                        : std::move(*copied.error_if());
    fs::remove(path, status);
    if (status)
    {
        error.message += "; cannot remove incomplete extracted file: " + status.message();
    }

    return Result<void>::failure(std::move(error));
}

Result<void> verify_tar_end(std::istream &archive, Block &header, bool has_members, const Cancellation &stop)
{
    auto block = read(archive, header);
    if (!block)
    {
        return block;
    }

    if (!padding(header) || !has_members)
    {
        return Result<void>::failure(invalid_archive("Invalid end of archive"));
    }

    while (archive.read(header.data(), static_cast<std::streamsize>(header.size())))
    {
        auto permitted = checkpoint(stop);
        if (!permitted)
        {
            return permitted;
        }

        if (!padding(header))
        {
            return Result<void>::failure(invalid_archive("Unexpected data after the end of archive"));
        }
    }

    if (!archive.eof() || archive.bad() || archive.gcount())
    {
        return Result<void>::failure(invalid_archive("Invalid archive padding"));
    }

    return Result<void>::success();
}

Result<void> read_member_padding(std::istream &archive, std::uint64_t size)
{
    const auto pad = static_cast<size_t>((block_size - size % block_size) % block_size);
    if (pad)
    {
        Block bytes{};
        auto read_padding = read(archive, std::span(bytes).first(pad));
        if (!read_padding)
        {
            return read_padding;
        }

        if (!padding(bytes))
        {
            return Result<void>::failure(invalid_archive("Invalid member padding"));
        }
    }

    return Result<void>::success();
}

Result<void> extract_member(std::istream &archive, const Block &header, Entries &entries,
                            std::set<fs::path> &headers, const fs::path &destination,
                            const Cancellation &stop)
{
    auto checked = check_header(header);
    if (!checked)
    {
        return checked;
    }

    const auto type = header[type_offset];
    const bool directory = type == '5';
    if (!directory && type != '0' && type != '\0')
    {
        return Result<void>::failure(invalid_archive("Only regular files and directories are supported"));
    }

    const auto prefix = field(header, prefix_offset, prefix_length);
    const auto name = field(header, 0, name_length);
    auto size = octal(field(header, size_offset, size_length));
    if (auto *error = size.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (name.empty() || (directory && *size.value_if()))
    {
        return Result<void>::failure(invalid_archive("Missing path or invalid directory size"));
    }

    auto relative = register_entry(
        entries, prefix.empty() ? std::string(name) : std::string(prefix) + '/' + std::string(name),
        directory, destination);
    if (auto *error = relative.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (!headers.insert(*relative.value_if()).second)
    {
        return Result<void>::failure(invalid_archive("Duplicate archive member"));
    }

    if (directory)
    {
        return Result<void>::success();
    }

    const auto file = destination.empty() ? fs::path{} : destination / *relative.value_if();
    auto unpacked = unpack_file(archive, file, *size.value_if(), stop);
    if (!unpacked)
    {
        return unpacked;
    }

    return read_member_padding(archive, *size.value_if());
}
} // namespace

Result<void> scan_archive(const fs::path &path, const fs::path &destination, const Cancellation &stop)
{
    std::error_code status;
    const auto bytes = fs::file_size(path, status);
    if (status)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Cannot inspect managed archive: " + status.message()});
    }

    if (bytes > max_bytes)
    {
        return Result<void>::failure(invalid_archive("Archive exceeds the 8 GiB limit"));
    }

    std::ifstream archive(path, std::ios::binary);
    if (!archive)
    {
        return Result<void>::failure({ErrorCode::IoFailure, "Cannot open managed archive"});
    }

    Entries entries;
    std::set<fs::path> headers;
    Block header{};
    for (;;)
    {
        auto permitted = checkpoint(stop);
        if (!permitted)
        {
            return permitted;
        }

        auto incoming = read(archive, header);
        if (!incoming)
        {
            return incoming;
        }

        if (padding(header))
        {
            return verify_tar_end(archive, header, !headers.empty(), stop);
        }

        auto member = extract_member(archive, header, entries, headers, destination, stop);
        if (!member)
        {
            return member;
        }
    }
}
} // namespace dh::provisioning::detail
