#include "manifest_encoding.hpp"
#include <artifacts/publication_compatibility.hpp>
#include <map>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/publication_paths.hpp>

namespace fs = std::filesystem;

namespace dh::artifacts
{
namespace
{
struct LessPath
{
    bool operator()(const fs::path &left, const fs::path &right) const
    {
        return platform::host_path_less(left, right);
    }
};

} // namespace

Result<void> validate_inventory(const FileInventory &files)
{
    if (files.empty())
    {
        return Result<void>::failure({ErrorCode::InvalidInput, "Artifact manifest has no files"});
    }

    // Remember the original spelling of directory prefixes as well as files.
    std::map<fs::path, bool, LessPath> entries;
    for (const auto &[name, evidence] : files)
    {
        if (evidence.sha256.size() != sha256_bytes * 2 ||
            evidence.sha256.find_first_not_of(lower_hex) != std::string::npos)
        {
            return Result<void>::failure(
                {ErrorCode::InvalidInput, "Invalid staged SHA-256 evidence: " + name});
        }

        fs::path prefix;
        std::string_view rest = name;
        for (;;)
        {
            const auto slash = rest.find('/');
            const auto component = rest.substr(0, slash);
            auto valid = validate_path_component(component);
            if (!valid)
            {
                return valid;
            }

            auto decoded = platform::path_from_utf8(component);
            if (auto *error = decoded.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            prefix /= *decoded.value_if();
            const bool file = slash == std::string_view::npos;
            const auto [entry, fresh] = entries.emplace(prefix, file);
            if (!fresh && (file || entry->second || entry->first.native() != prefix.native()))
            {
                return Result<void>::failure(
                    {ErrorCode::InvalidInput, "Colliding artifact manifest paths: " + name});
            }

            if (file)
            {
                break;
            }

            rest.remove_prefix(slash + 1);
        }
    }

    return Result<void>::success();
}
} // namespace dh::artifacts
