#include "check.h"

#include <exception>
#include <string_view>

// Run every test case, or only those whose name contains the first argument.
int main(int argc, char* argv[])
{
    const std::string_view filter = argc > 1 ? argv[1] : "";

    int ran = 0;
    for (const check::TestCase& test : check::registry()) {
        if (std::string_view{test.name}.find(filter) == std::string_view::npos) {
            continue;
        }

        const int failures_before = check::failure_count();
        try {
            test.run();
        } catch (const check::Abort&) {
            // REQUIRE already recorded the failure.
        } catch (const std::exception& error) {
            check::fail(__FILE__, __LINE__, std::string{"unexpected exception: "} + error.what());
        }
        if (check::failure_count() != failures_before) {
            std::cerr << "FAILED: " << test.name << '\n';
        }
        ++ran;
    }

    std::cout << ran << " test cases, " << check::failure_count() << " failed checks\n";
    return ran > 0 && check::failure_count() == 0 ? 0 : 1;
}
