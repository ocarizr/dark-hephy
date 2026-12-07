#include <iostream>
#include <string_view>

int main(int argc, char* argv[])
{
    if (argc == 2 && std::string_view{argv[1]} == "--version")
    {
        std::cout << "darkhephy 0.0.0-dev\n";
        return 0;
    }

    if (argc == 2 && std::string_view{argv[1]} == "--help")
    {
        std::cout << "Usage: darkhephy --version | --help\n";
        return 0;
    }

    std::cerr << "Unknown invocation. Run darkhephy --help.\n";
    return 2;
}
