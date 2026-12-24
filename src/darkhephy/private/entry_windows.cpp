#include "entry.hpp"
#include <iostream>
#include <platform_contracts/paths.hpp>
#include <vector>

int wmain(int argc, wchar_t **argv)
{
    std::vector<std::string> arguments;
    arguments.reserve(static_cast<size_t>(argc));
    for (int i = 0; i < argc; ++i)
    {
        auto encoded = dh::platform::path_to_utf8(argv[i]);
        if (const auto *error = encoded.error_if())
        {
            std::cerr << error->message << '\n';
            return 3;
        }

        arguments.push_back(std::move(*encoded.value_if()));
    }

    return dh::production::start(arguments);
}
