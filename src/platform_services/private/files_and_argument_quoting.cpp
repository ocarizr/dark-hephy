#include <cstdlib>
#include <fstream>
#include <platform_contracts/files.hpp>
#include <platform_contracts/process.hpp>

namespace dh::platform
{
std::optional<std::string> environment_bytes(std::string_view name)
{
    if (const auto *value = std::getenv(std::string(name).c_str()))
    {
        return std::string(value);
    }

    return {};
}

Result<std::string> read_file(const std::filesystem::path &path, std::string_view open_failure)
{
    std::ifstream input(path, std::ios::binary);
    if (!input)
    {
        return Result<std::string>::failure({ErrorCode::IoFailure, std::string(open_failure)});
    }

    std::string contents;
    char buffer[8192];
    while (input.read(buffer, sizeof buffer))
    {
        contents.append(buffer, sizeof buffer);
    }

    if (input.bad() || !input.eof())
    {
        return Result<std::string>::failure({ErrorCode::IoFailure, std::string(open_failure)});
    }

    contents.append(buffer, static_cast<size_t>(input.gcount()));
    input.clear();
    input.close();
    if (!input)
    {
        return Result<std::string>::failure({ErrorCode::IoFailure, std::string(open_failure)});
    }

    return Result<std::string>::success(std::move(contents));
}

std::wstring quote_windows_argument(std::wstring_view argument)
{
    std::wstring result = L"\"";
    size_t slashes = 0;
    for (auto character : argument)
    {
        if (character == L'\\')
        {
            ++slashes;
            continue;
        }

        result.append(character == L'"' ? 2 * slashes + 1 : slashes, L'\\');
        result += character;
        slashes = 0;
    }

    return result.append(slashes * 2, L'\\') + L"\"";
}

} // namespace dh::platform
