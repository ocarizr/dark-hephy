#include "darkhephy/artifacts/artifacts.hpp"
#include "darkhephy/platform_contracts/legacy/paths.hpp"
#include "provisioning_detail.hpp"
#include <algorithm>
#include <array>
#include <darkhephy/platform_contracts/publication_paths.hpp>
#include <fstream>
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

[[noreturn]] void invalid(std::string_view reason)
{
    throw Error(Failure::Integrity, "Invalid managed USTAR archive. " + std::string(reason));
}

std::string_view field(const Block &header, size_t start, size_t length)
{
    const std::string_view bytes(header.data() + start, length);
    return bytes.substr(0, bytes.find('\0'));
}

std::uint64_t octal(std::string_view text)
{
    const auto first = text.find_first_not_of(' ');
    if (first == std::string_view::npos)
    {
        invalid("Missing numeric header field");
    }

    text.remove_prefix(first);
    std::uint64_t number = 0;
    bool digits = false;
    while (!text.empty())
    {
        const auto digit = text.front();
        if (digit == ' ')
        {
            if (text.find_first_not_of(' ') != std::string_view::npos)
            {
                invalid("Invalid padding in octal header field");
            }

            break;
        }

        if (digit < '0' || digit > '7' || number > (max_bytes >> 3))
        {
            invalid("Unsupported octal header field");
        }

        digits = true;
        number = (number << 3) + static_cast<unsigned>(digit - '0');
        text.remove_prefix(1);
    }

    if (!digits)
    {
        invalid("Missing octal header value");
    }

    return number;
}

void read(std::istream &archive, std::span<char> bytes)
{
    if (!archive.read(bytes.data(), static_cast<std::streamsize>(bytes.size())))
    {
        invalid("Truncated data");
    }
}

bool padding(const Block &block)
{
    return std::ranges::all_of(block, [](char byte) { return byte == 0; });
}

void check_header(const Block &header)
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

    if (checksum != octal(field(header, checksum_offset, checksum_length)) ||
        std::string_view(header.data() + format_offset, 8) != std::string_view("ustar\0"
                                                                               "00",
                                                                               8))
    {
        invalid("Unsupported header or header checksum mismatch");
    }
}

struct FileNameLess
{
    bool operator()(const fs::path &left, const fs::path &right) const
    {
        return platform::host_path_less(left, right);
    }
};

using Entries = std::map<fs::path, bool, FileNameLess>;

void register_prefix(Entries &entries, const fs::path &path, bool needs_directory,
                     const fs::path &destination)
{
    const auto [position, inserted] = entries.try_emplace(path, needs_directory);
    if ((!inserted && (!needs_directory || !position->second || position->first != path)) ||
        entries.size() > max_entries)
    {
        invalid("Conflicting path or too many entries");
    }

    if (inserted && !destination.empty() && needs_directory && !fs::create_directory(destination / path))
    {
        invalid("Directory aliases an existing path");
    }
}

fs::path register_entry(Entries &entries, std::string_view name, bool directory, const fs::path &destination)
{
    if (directory && name.ends_with('/'))
    {
        name.remove_suffix(1);
    }

    fs::path path;
    while (!name.empty())
    {
        const auto split = name.find('/');
        const auto component = name.substr(0, split);
        artifacts::validate_path_component(component);
        if (component.find('~') != std::string_view::npos)
        {
            invalid("Filename aliases are unsupported");
        }

        path /= from_utf8(component);
        if (artifacts::contains_path(fs::path(receipt_filename), path))
        {
            invalid("Path uses the reserved preparation receipt name");
        }

        const bool needs_directory = directory || split != std::string_view::npos;
        register_prefix(entries, path, needs_directory, destination);

        if (split == std::string_view::npos)
        {
            return path;
        }

        name.remove_prefix(split + 1);
    }

    invalid("Empty path component");
}

void unpack_file(std::istream &archive, const fs::path &path, std::uint64_t size, const Cancellation &stop)
{
    std::ofstream output;
    if (!path.empty())
    {
        if (detail::exists(path))
        {
            invalid("File aliases an existing path");
        }

        output.open(path, std::ios::binary);
        if (!output)
        {
            throw Error(Failure::Unavailable, "Cannot create extracted file: " + path_utf8(path));
        }
    }

    std::vector<char> buffer(copy_buffer_bytes);
    while (size)
    {
        check_cancellation(stop);
        const auto count = static_cast<size_t>(std::min<std::uint64_t>(size, buffer.size()));
        read(archive, std::span(buffer).first(count));
        if (output.is_open() && !output.write(buffer.data(), static_cast<std::streamsize>(count)))
        {
            throw Error(Failure::Unavailable, "Cannot write extracted file: " + path_utf8(path));
        }

        size -= count;
    }

    if (output.is_open())
    {
        output.close();
        if (!output)
        {
            throw Error(Failure::Unavailable, "Cannot close extracted file: " + path_utf8(path));
        }
    }
}

void verify_tar_end(std::istream &archive, Block &header, bool has_members, const Cancellation &stop)
{
    read(archive, header);
    if (!padding(header) || !has_members)
    {
        invalid("Invalid end of archive");
    }

    while (archive.read(header.data(), static_cast<std::streamsize>(header.size())))
    {
        check_cancellation(stop);
        if (!padding(header))
        {
            invalid("Unexpected data after the end of archive");
        }
    }

    if (!archive.eof() || archive.bad() || archive.gcount())
    {
        invalid("Invalid archive padding");
    }
}

void read_member_padding(std::istream &archive, std::uint64_t size)
{
    const auto pad = static_cast<size_t>((block_size - size % block_size) % block_size);
    if (pad)
    {
        Block bytes{};
        read(archive, std::span(bytes).first(pad));
        if (!padding(bytes))
        {
            invalid("Invalid member padding");
        }
    }
}
} // namespace

void scan_archive(const fs::path &path, const fs::path &destination, const Cancellation &stop)
{
    if (fs::file_size(path) > max_bytes)
    {
        invalid("Archive exceeds the 8 GiB limit");
    }

    std::ifstream archive(path, std::ios::binary);
    Entries entries;
    std::set<fs::path> headers;
    Block header{};
    for (;;)
    {
        check_cancellation(stop);
        read(archive, header);
        if (padding(header))
        {
            verify_tar_end(archive, header, !headers.empty(), stop);
            return;
        }

        check_header(header);
        const auto type = header[type_offset];
        const bool directory = type == '5';
        if (!directory && type != '0' && type != '\0')
        {
            invalid("Only regular files and directories are supported");
        }

        const auto prefix = field(header, prefix_offset, prefix_length);
        const auto name = field(header, 0, name_length);
        const auto size = octal(field(header, size_offset, size_length));
        if (name.empty() || (directory && size))
        {
            invalid("Missing path or invalid directory size");
        }

        const auto relative = register_entry(
            entries, prefix.empty() ? std::string(name) : std::string(prefix) + '/' + std::string(name),
            directory, destination);
        if (!headers.insert(relative).second)
        {
            invalid("Duplicate archive member");
        }

        if (!directory)
        {
            unpack_file(archive, destination.empty() ? fs::path{} : destination / relative, size, stop);
            read_member_padding(archive, size);
        }
    }
}
} // namespace dh::provisioning::detail
