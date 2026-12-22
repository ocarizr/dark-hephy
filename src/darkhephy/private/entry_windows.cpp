#include "entry.hpp"
#include <darkhephy/platform_contracts/paths.hpp>
#include <iostream>
#include <vector>

int wmain(int argc, wchar_t **argv)
{
    try
    {
        std::vector<std::string> arguments;
        arguments.reserve(static_cast<size_t>(argc));
        for (int i = 0; i < argc; ++i)
        {
            arguments.push_back(dh::path_utf8(argv[i]));
        }

        return dh::production::start(arguments);
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 3;
    }
}
