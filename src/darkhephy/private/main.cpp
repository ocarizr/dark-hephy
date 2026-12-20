#include "darkhephy/cli/command_line.hpp"
#include "darkhephy/directory/directory_provider.hpp"
#include "darkhephy/http/http_provider.hpp"
#include "production/commands.hpp"
#include <darkhephy/platform_contracts/effects.hpp>
#include <darkhephy/platform_contracts/paths.hpp>
#include <iostream>
#include <vector>

namespace
{
const dh::production::Providers providers{
    [](dh::UnrealTools tools) { return dh::UnrealOperationPorts(std::move(tools)); },
    [](std::filesystem::path destination,
       const dh::artifacts::ZipExport *archive) -> std::unique_ptr<dh::artifacts::PublicationProvider> {
        return std::make_unique<dh::artifacts::DirectoryProvider>(std::move(destination), archive);
    },
    [](dh::artifacts::HttpPublication settings, const dh::artifacts::ZipExport &archive,
       dh::artifacts::PublicationBearer bearer) -> std::unique_ptr<dh::artifacts::PublicationProvider> {
        return std::make_unique<dh::artifacts::HttpProvider>(std::move(settings), archive, std::move(bearer));
    }};

int start(std::span<const std::string> arguments)
{
    constexpr dh::EngineAdapter engines[]{dh::unreal_adapter};
    return dh::cli::command_line(arguments, dh::production::commands(engines, providers), std::cout,
                                 std::cerr, dh::platform::binary_stdout);
}

template <class Character> int start(int argc, Character **argv)
{
    try
    {
        std::vector<std::string> arguments;
        arguments.reserve(static_cast<size_t>(argc));
        for (int i = 0; i < argc; ++i)
        {
#ifdef _WIN32
            arguments.push_back(dh::path_utf8(argv[i]));
#else
            arguments.emplace_back(argv[i]);
#endif
        }

        return start(arguments);
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 3;
    }
}
} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t **argv)
{
    return start(argc, argv);
}
#else
int main(int argc, char **argv)
{
    return start(argc, argv);
}
#endif
