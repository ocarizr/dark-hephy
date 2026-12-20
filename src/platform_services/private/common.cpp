#include <cstdlib>
#include <darkhephy/platform_contracts/files.hpp>
#include <darkhephy/platform_contracts/process.hpp>
#include <fstream>
#include <sstream>
#include <stdexcept>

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

std::string read_file(const std::filesystem::path &path, std::string_view open_failure)
{
    std::ifstream input(path, std::ios::binary);
    if (!input)
    {
        throw std::runtime_error(std::string(open_failure));
    }

    input.exceptions(std::ios::badbit);
    std::ostringstream contents;
    contents << input.rdbuf();
    return contents.str();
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
