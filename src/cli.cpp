#include "cli.h"

#include "io/files.h"
#include "io/image_file.h"
#include "io/scene_file.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <memory>
#include <ostream>
#include <sstream>
#include <system_error>
#include <thread>

namespace lt {
namespace {

constexpr int max_image_side = 4096;
constexpr int max_ray_depth = 64;
constexpr int max_samples = 65536;
constexpr int max_threads = 256;

constexpr std::array<std::string_view, 2> accelerator_names{"bvh", "none"};

// Not called quoted: a call with a std::string would find std::quoted instead.
std::string quote(std::string_view text)
{
    return "'" + std::string{text} + "'";
}

std::string join(std::span<const std::string_view> names)
{
    std::string list;
    for (const std::string_view name : names) {
        if (!list.empty()) {
            list += ", ";
        }
        list += name;
    }
    return list;
}

// Throws unless name is one of names. kind says what they are.
void check_choice(std::string_view kind, std::span<const std::string_view> names,
                  std::string_view name)
{
    if (std::find(names.begin(), names.end(), name) == names.end()) {
        throw UsageError("unknown " + std::string{kind} + " " + quote(name) +
                         "; choose one of: " + join(names));
    }
}

int parse_integer(std::string_view option, std::string_view text, int low, int high)
{
    int value = 0;
    const char* const end = text.data() + text.size();
    const auto [parsed_end, error] = std::from_chars(text.data(), end, value);
    if (error != std::errc{} || parsed_end != end || value < low || value > high) {
        throw UsageError(std::string{option} + " must be an integer from " + std::to_string(low) +
                         " to " + std::to_string(high));
    }
    return value;
}

int parse_side(std::string_view option, std::string_view text)
{
    return parse_integer(option, text, 1, max_image_side);
}

int parse_samples(std::string_view option, std::string_view text)
{
    const int samples = parse_integer(option, text, 1, max_samples);
    if (grid_side(samples) == 0) {
        throw UsageError(std::string{option} + " must be a square number, such as 4, 16 or 64");
    }
    return samples;
}

// How many threads the processor runs at once.
int hardware_threads()
{
    return std::clamp(static_cast<int>(std::thread::hardware_concurrency()), 1, max_threads);
}

// An option that takes a value, and what it does with it.
struct Option {
    std::string_view name;
    void (*apply)(CliOptions& options, std::string_view name, std::string_view value);
};

constexpr Option option_table[] = {
    {"--scene",
     [](CliOptions& options, std::string_view, std::string_view value) { options.scene = value; }},
    {"--output",
     [](CliOptions& options, std::string_view, std::string_view value) {
         options.output = std::filesystem::path{std::string{value}};
     }},
    {"--width",
     [](CliOptions& options, std::string_view name, std::string_view value) {
         options.render.width = parse_side(name, value);
     }},
    {"--height",
     [](CliOptions& options, std::string_view name, std::string_view value) {
         options.render.height = parse_side(name, value);
     }},
    {"--size",
     [](CliOptions& options, std::string_view name, std::string_view value) {
         options.render.width = options.render.height = parse_side(name, value);
     }},
    {"--pixel-samples",
     [](CliOptions& options, std::string_view name, std::string_view value) {
         options.render.samples_per_pixel = parse_samples(name, value);
     }},
    {"--light-samples",
     [](CliOptions& options, std::string_view name, std::string_view value) {
         options.integrator_options.light_samples = parse_samples(name, value);
     }},
    {"--sampler",
     [](CliOptions& options, std::string_view, std::string_view value) {
         check_choice("sampler", sample_pattern_names(), value);
         options.render.pattern = parse_sample_pattern(value);
     }},
    {"--seed",
     [](CliOptions& options, std::string_view name, std::string_view value) {
         options.render.seed = static_cast<std::uint64_t>(
             parse_integer(name, value, 0, std::numeric_limits<int>::max()));
     }},
    {"--integrator",
     [](CliOptions& options, std::string_view, std::string_view value) {
         options.integrator = value;
     }},
    {"--max-depth",
     [](CliOptions& options, std::string_view name, std::string_view value) {
         options.integrator_options.max_depth = parse_integer(name, value, 0, max_ray_depth);
     }},
    {"--strategy",
     [](CliOptions& options, std::string_view, std::string_view value) {
         check_choice("strategy", path_strategy_names(), value);
         options.integrator_options.path_strategy = parse_path_strategy(value);
     }},
    {"--accel",
     [](CliOptions& options, std::string_view, std::string_view value) {
         check_choice("accelerator", accelerator_names, value);
         options.use_bvh = value == "bvh";
     }},
    {"--threads",
     [](CliOptions& options, std::string_view name, std::string_view value) {
         options.render.threads = parse_integer(name, value, 1, max_threads);
     }},
};

std::string format_seconds(std::chrono::duration<double> time)
{
    std::ostringstream text;
    text << std::fixed << std::setprecision(2) << time.count() << " s";
    return text.str();
}

}  // namespace

std::string usage()
{
    return "Usage: lumentrace --scene FILE --output FILE [options]\n"
           "\n"
           "  --scene FILE        Scene to render: a .json file, such as scenes/shapes.json\n"
           "  --output FILE       Image file to write, a .png file\n"
           "  --width N           Image width in pixels (default 512)\n"
           "  --height N          Image height in pixels (default 512)\n"
           "  --size N            Set the width and the height to N\n"
           "  --pixel-samples N   Rays through each pixel, a square number: smoother edges\n"
           "                      and, with path, less noise (default 1)\n"
           "  --light-samples N   Soft shadows: rays to each area light, a square number\n"
           "                      (default 16)\n"
           "  --sampler NAME      Where these rays go: " + join(sample_pattern_names()) + "\n"
           "                      (default jittered)\n"
           "  --seed N            Choose other random numbers (default 0)\n"
           "  --integrator NAME   Lighting method: " + join(integrator_names()) + "\n"
           "                      (default whitted)\n"
           "  --max-depth N       Bounces of a ray: off mirrors and glass, or with path off\n"
           "                      any surface; 0 turns them off (default 5)\n"
           "  --strategy NAME     How a path looks for light: " + join(path_strategy_names()) +
           "\n"
           "                      (default mis)\n"
           "  --accel NAME        How to find what a ray hits: in a tree of boxes (bvh), or by\n"
           "                      trying every object (none); the image is the same\n"
           "                      (default bvh)\n"
           "  --threads N         Threads to render on (default: all the processor has)\n"
           "  --help              Show this message\n";
}

CliOptions parse_options(std::span<const std::string_view> arguments)
{
    CliOptions options;
    options.render.threads = hardware_threads();
    for (std::size_t i = 0; i < arguments.size(); ++i) {
        const std::string_view name = arguments[i];
        if (name == "--help" || name == "-h") {
            options.help = true;
            return options;
        }

        const Option* const option =
            std::find_if(std::begin(option_table), std::end(option_table),
                         [&](const Option& candidate) { return candidate.name == name; });
        if (option == std::end(option_table)) {
            const char* const problem =
                name.starts_with('-') ? "unknown option " : "unexpected argument ";
            throw UsageError(problem + quote(name));
        }
        if (i + 1 == arguments.size()) {
            throw UsageError("missing value for " + std::string{name});
        }
        option->apply(options, name, arguments[++i]);
    }

    if (options.scene.empty()) {
        throw UsageError("--scene is required");
    }
    if (lowercase_extension(std::filesystem::path{options.scene}) != ".json") {
        throw UsageError("unsupported scene file " + quote(options.scene) +
                         "; the scene file must end in .json");
    }
    check_choice("integrator", integrator_names(), options.integrator);
    if (options.output.empty()) {
        throw UsageError("--output is required");
    }
    if (lowercase_extension(options.output) != ".png") {
        throw UsageError("unsupported output format " +
                         quote(options.output.extension().string()) +
                         "; the output file must end in .png");
    }

    return options;
}

int run_cli(std::span<const std::string_view> arguments, std::ostream& out, std::ostream& err)
{
    try {
        const CliOptions options = parse_options(arguments);
        if (options.help) {
            out << usage();
            return 0;
        }

        // Find out before rendering that the result has nowhere to go.
        const std::filesystem::path folder = options.output.parent_path();
        std::error_code ignored;
        if (!folder.empty() && !std::filesystem::is_directory(folder, ignored)) {
            throw std::runtime_error("output folder does not exist: " + folder.string());
        }

        Scene scene = load_scene(options.scene);
        if (options.use_bvh) {
            scene.build_bvh();
        }
        const std::unique_ptr<Integrator> integrator =
            make_integrator(options.integrator, options.integrator_options);
        err << "Rendering scene " << quote(options.scene) << " at " << options.render.width
            << " x " << options.render.height << " to " << options.output.string() << '\n';

        const auto start = std::chrono::steady_clock::now();
        const Image image = render(scene, *integrator, options.render);
        const int threads = options.render.threads;
        err << "Rendered in " << format_seconds(std::chrono::steady_clock::now() - start)
            << " on " << threads << (threads == 1 ? " thread" : " threads") << '\n';
        if (const std::size_t bad_pixels = count_non_finite(image); bad_pixels != 0) {
            err << "lumentrace: warning: " << bad_pixels
                << " pixels have no finite value and are written as black\n";
        }

        write_png(options.output, image);
        return 0;
    } catch (const UsageError& error) {
        err << "lumentrace: " << error.what() << "\nRun 'lumentrace --help' for usage.\n";
        return 2;
    } catch (const std::exception& error) {
        err << "lumentrace: " << error.what() << '\n';
        return 1;
    }
}

}  // namespace lt
