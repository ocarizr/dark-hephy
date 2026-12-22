#include "entry.hpp"
#include <iostream>
#include <vector>

int main(int argc, char **argv)
{
    try
    {
        std::vector<std::string> arguments;
        arguments.reserve(static_cast<size_t>(argc));
        for (int i = 0; i < argc; ++i)
        {
            arguments.emplace_back(argv[i]);
        }

        return dh::production::start(arguments);
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 3;
    }
}
