#include "app/cli.h"

#include <iostream>
#include <string_view>
#include <vector>

int main(int argc, char* argv[])
{
    // Skip the program name.
    const std::vector<std::string_view> arguments(argv + (argc > 0 ? 1 : 0), argv + argc);
    return lt::run(arguments, std::cout, std::cerr);
}
