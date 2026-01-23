#pragma once

#include <filesystem>
#include <iosfwd>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

namespace lt {

struct Options {
    bool help = false;
    std::string scene;  // A built-in scene, or the path of a .json file.
    std::string integrator = "whitted";
    int max_depth = 5;
    std::filesystem::path output;
    int width = 512;
    int height = 512;
    int pixel_samples = 1;
    int light_samples = 16;
    std::string sampler = "jittered";
    int seed = 0;
    std::optional<int> threads;  // If not given, as many as the processor runs at once.
};

// The command line does not make sense. The message says why.
class UsageError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

std::string usage();

// The arguments leave out the program name. Throws UsageError.
Options parse_options(std::span<const std::string_view> arguments);

// Run the command-line program and return its exit status: 0 on success,
// 1 when rendering or writing fails, 2 for a command line that is wrong.
// Nothing is written to the output path unless rendering succeeds.
int run(std::span<const std::string_view> arguments, std::ostream& out, std::ostream& err);

}  // namespace lt
