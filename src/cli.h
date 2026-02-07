#pragma once

#include "render/integrator.h"
#include "render/renderer.h"

#include <filesystem>
#include <iosfwd>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

namespace lt {

struct CliOptions {
    bool help = false;
    std::string scene;  // The path of a .json file.
    std::filesystem::path output;
    std::string integrator = "whitted";
    IntegratorOptions integrator_options;
    bool use_bvh = true;  // See Scene::build_bvh.

    RenderOptions render;  // By default it has as many threads as the processor runs.
};

// The command line does not make sense. The message says why.
class UsageError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

std::string usage();

// The arguments leave out the program name. Throws UsageError.
CliOptions parse_options(std::span<const std::string_view> arguments);

// Run the program and return its exit status: 0 on success, 1 when rendering or writing
// fails, 2 for a wrong command line. The output file is written only after rendering.
int run_cli(std::span<const std::string_view> arguments, std::ostream& out, std::ostream& err);

}  // namespace lt
