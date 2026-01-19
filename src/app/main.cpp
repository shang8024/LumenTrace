#include "app/cli.h"

#include <iostream>
#include <string_view>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace {

// On Windows lumentrace.manifest makes the program's strings UTF-8. This makes
// the console take what it prints as UTF-8 too, until the program ends.
class Utf8Console {
public:
#ifdef _WIN32
    Utf8Console() { SetConsoleOutputCP(CP_UTF8); }
    ~Utf8Console() { SetConsoleOutputCP(code_page_before_); }
    Utf8Console(const Utf8Console&) = delete;
    Utf8Console& operator=(const Utf8Console&) = delete;

private:
    UINT code_page_before_ = GetConsoleOutputCP();
#endif
};

}  // namespace

int main(int argc, char* argv[])
{
    [[maybe_unused]] const Utf8Console console{};

    // Skip the program name.
    const std::vector<std::string_view> arguments(argv + (argc > 0 ? 1 : 0), argv + argc);
    return lt::run(arguments, std::cout, std::cerr);
}
