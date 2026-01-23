#include "app/cli.h"

#include "io/files.h"
#include "io/image_file.h"
#include "io/scene_file.h"
#include "render/integrator.h"
#include "render/renderer.h"
#include "sampling/sampler.h"
#include "scene/presets.h"

#include <algorithm>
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

// Not called quoted: a call with a std::string would find std::quoted instead.
std::string in_quotes(std::string_view text)
{
    return "'" + std::string{text} + "'";
}

std::string joined(std::span<const std::string_view> names)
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

bool contains(std::span<const std::string_view> names, std::string_view name)
{
    return std::find(names.begin(), names.end(), name) != names.end();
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

bool is_scene_file(std::string_view scene)
{
    return lowercase_extension(std::filesystem::path{std::string{scene}}) == ".json";
}

Scene open_scene(const std::string& scene)
{
    return is_scene_file(scene) ? load_scene(scene) : make_scene(scene);
}

int parse_side(std::string_view option, std::string_view text)
{
    return parse_integer(option, text, 1, max_image_side);
}

int parse_samples(std::string_view option, std::string_view text)
{
    const int samples = parse_integer(option, text, 1, max_samples);
    if (samples_per_side(samples) == 0) {
        throw UsageError(std::string{option} + " must be a square number, such as 4, 16 or 64");
    }
    return samples;
}

// How many threads the processor runs at once.
int processor_threads()
{
    return std::clamp(static_cast<int>(std::thread::hardware_concurrency()), 1, max_threads);
}

std::string in_seconds(std::chrono::duration<double> time)
{
    std::ostringstream text;
    text << std::fixed << std::setprecision(2) << time.count() << " s";
    return text.str();
}

}  // namespace

std::string usage()
{
    return "Usage: lumentrace --scene SCENE --output FILE [options]\n"
           "\n"
           "  --scene SCENE       Scene to render: a .json file, or a built-in scene:\n"
           "                      " + joined(scene_names()) + "\n"
           "  --output FILE       Image file to write: .png, or .ppm for linear values\n"
           "  --width N           Image width in pixels (default 512)\n"
           "  --height N          Image height in pixels (default 512)\n"
           "  --size N            Set the width and the height to N\n"
           "  --pixel-samples N   Anti-aliasing: rays through each pixel, a square number\n"
           "                      (default 1)\n"
           "  --light-samples N   Soft shadows: rays to each area light, a square number\n"
           "                      (default 16)\n"
           "  --sampler NAME      Where these rays go: " + joined(sample_pattern_names()) + "\n"
           "                      (default jittered)\n"
           "  --seed N            Choose other random numbers (default 0)\n"
           "  --integrator NAME   Lighting method: " + joined(integrator_names()) +
           " (default whitted)\n"
           "  --max-depth N       Mirrors and glass surfaces in a row for a ray (default 5)\n"
           "  --threads N         Threads to render on (default: all the processor has)\n"
           "  --help              Show this message\n";
}

Options parse_options(std::span<const std::string_view> arguments)
{
    Options options;
    for (std::size_t i = 0; i < arguments.size(); ++i) {
        const std::string_view option = arguments[i];
        if (option == "--help" || option == "-h") {
            options.help = true;
            return options;
        }

        const bool known = option == "--scene" || option == "--output" || option == "--width" ||
                           option == "--height" || option == "--size" ||
                           option == "--pixel-samples" || option == "--light-samples" ||
                           option == "--sampler" || option == "--seed" ||
                           option == "--integrator" || option == "--max-depth" ||
                           option == "--threads";
        if (!known) {
            const char* const problem =
                option.starts_with('-') ? "unknown option " : "unexpected argument ";
            throw UsageError(problem + in_quotes(option));
        }
        if (i + 1 == arguments.size()) {
            throw UsageError("missing value for " + std::string{option});
        }
        const std::string_view value = arguments[++i];

        if (option == "--scene") {
            options.scene = value;
        } else if (option == "--output") {
            options.output = std::filesystem::path{std::string{value}};
        } else if (option == "--integrator") {
            options.integrator = value;
        } else if (option == "--max-depth") {
            options.max_depth = parse_integer(option, value, 0, max_ray_depth);
        } else if (option == "--pixel-samples") {
            options.pixel_samples = parse_samples(option, value);
        } else if (option == "--light-samples") {
            options.light_samples = parse_samples(option, value);
        } else if (option == "--sampler") {
            options.sampler = value;
        } else if (option == "--threads") {
            options.threads = parse_integer(option, value, 1, max_threads);
        } else if (option == "--seed") {
            options.seed = parse_integer(option, value, 0, std::numeric_limits<int>::max());
        } else if (option == "--width") {
            options.width = parse_side(option, value);
        } else if (option == "--height") {
            options.height = parse_side(option, value);
        } else {
            options.width = options.height = parse_side(option, value);
        }
    }

    if (options.scene.empty()) {
        throw UsageError("--scene is required");
    }
    if (!is_scene_file(options.scene) && !contains(scene_names(), options.scene)) {
        throw UsageError("unknown scene " + in_quotes(options.scene) +
                         "; give a .json file or one of: " + joined(scene_names()));
    }
    if (!contains(integrator_names(), options.integrator)) {
        throw UsageError("unknown integrator " + in_quotes(options.integrator) +
                         "; choose one of: " + joined(integrator_names()));
    }
    if (!contains(sample_pattern_names(), options.sampler)) {
        throw UsageError("unknown sampler " + in_quotes(options.sampler) +
                         "; choose one of: " + joined(sample_pattern_names()));
    }
    if (options.output.empty()) {
        throw UsageError("--output is required");
    }
    if (!is_image_file(options.output)) {
        throw UsageError("unsupported output format " +
                         in_quotes(options.output.extension().string()) +
                         "; the output file must end in .png or .ppm");
    }

    return options;
}

int run(std::span<const std::string_view> arguments, std::ostream& out, std::ostream& err)
{
    try {
        const Options options = parse_options(arguments);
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

        const Scene scene = open_scene(options.scene);
        const std::unique_ptr<Integrator> integrator = make_integrator(
            options.integrator,
            {.max_depth = options.max_depth, .light_samples = options.light_samples});
        err << "Rendering scene " << in_quotes(options.scene) << " at " << options.width << " x "
            << options.height << " to " << options.output.string() << '\n';

        const RenderSettings settings{.width = options.width,
                                      .height = options.height,
                                      .samples_per_pixel = options.pixel_samples,
                                      .pattern = sample_pattern(options.sampler),
                                      .seed = static_cast<std::uint64_t>(options.seed),
                                      .threads = options.threads.value_or(processor_threads())};
        const auto start = std::chrono::steady_clock::now();
        const Image image = render(scene, *integrator, settings);
        err << "Rendered in " << in_seconds(std::chrono::steady_clock::now() - start) << " on "
            << settings.threads << (settings.threads == 1 ? " thread" : " threads") << '\n';
        if (const std::size_t bad_pixels = count_non_finite(image); bad_pixels != 0) {
            err << "lumentrace: warning: " << bad_pixels
                << " pixels have no finite value and are written as black\n";
        }

        write_image(options.output, image);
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
