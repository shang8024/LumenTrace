#include "support.h"

#include "cli.h"
#include "io/image_file.h"
#include "io/scene_file.h"
#include "render/integrator.h"
#include "render/renderer.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <initializer_list>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

using namespace lt;

namespace {

using Arguments = std::initializer_list<std::string_view>;

std::span<const std::string_view> as_span(Arguments arguments)
{
    return {arguments.begin(), arguments.size()};
}

CliOptions parse(Arguments arguments)
{
    return parse_options(as_span(arguments));
}

// The message of the UsageError these arguments cause, or "" if they are fine.
std::string usage_error(Arguments arguments)
{
    try {
        static_cast<void>(parse(arguments));
    } catch (const UsageError& error) {
        return error.what();
    }
    return "";
}

bool contains(const std::string& text, std::string_view part)
{
    return text.find(part) != std::string::npos;
}

// How many threads the program renders on unless it is told otherwise.
int hardware_threads()
{
    return std::clamp(static_cast<int>(std::thread::hardware_concurrency()), 1, 256);
}

// The scene files that the tests render.
const std::string sphere = test::scene_path("sphere.json").string();
const std::string shapes = test::scene_path("shapes.json").string();
const std::string mirror = test::scene_path("mirror.json").string();
const std::string lights = test::scene_path("lights.json").string();

struct RunResult {
    int status;
    std::string out;
    std::string err;
};

RunResult run_program(Arguments arguments)
{
    std::ostringstream out;
    std::ostringstream err;
    const int status = run_cli(as_span(arguments), out, err);
    return {status, out.str(), err.str()};
}

}  // namespace

TEST_CASE("cli: a scene and an output file are enough")
{
    const CliOptions options = parse({"--scene", "sphere.json", "--output", "out.png"});
    CHECK(!options.help);
    CHECK(options.scene == "sphere.json");
    CHECK(options.integrator == "whitted");
    CHECK(options.integrator_options.max_depth == 5);
    CHECK(options.output == std::filesystem::path{"out.png"});
    CHECK(options.render.width == 512);
    CHECK(options.render.height == 512);
    CHECK(options.render.samples_per_pixel == 1);
    CHECK(options.integrator_options.light_samples == 16);
    CHECK(options.integrator_options.path_strategy == PathStrategy::mis);
    CHECK(options.render.pattern == SamplePattern::jittered);
    CHECK(options.render.seed == 0u);
    CHECK(options.use_bvh);
    CHECK(options.render.threads == hardware_threads());
}

TEST_CASE("cli: the image size can be set as a whole or one side at a time")
{
    const CliOptions square =
        parse({"--scene", "shapes.json", "--output", "a.png", "--size", "64"});
    CHECK(square.render.width == 64);
    CHECK(square.render.height == 64);

    const CliOptions wide =
        parse({"--width", "320", "--height", "200", "--output", "a.png", "--scene", "shapes.json"});
    CHECK(wide.render.width == 320);
    CHECK(wide.render.height == 200);

    // A later option replaces an earlier one.
    const CliOptions replaced =
        parse({"--scene", "shapes.json", "--output", "a.png", "--size", "64", "--height", "48"});
    CHECK(replaced.render.width == 64);
    CHECK(replaced.render.height == 48);
}

TEST_CASE("cli: the integrator and the file name's letter case are free")
{
    const CliOptions options =
        parse({"--scene", "sphere.json", "--integrator", "normals", "--output", "OUT.PNG"});
    CHECK(options.integrator == "normals");
    CHECK(options.output == std::filesystem::path{"OUT.PNG"});
    CHECK(usage_error({"--scene", "sphere.json", "--output", "Out.Png"}).empty());
    CHECK(usage_error({"--scene", "Any.JSON", "--output", "out.png"}).empty());
}

TEST_CASE("cli: asking for help needs nothing else")
{
    CHECK(parse({"--help"}).help);
    CHECK(parse({"-h"}).help);
    CHECK(parse({"--size", "64", "--help"}).help);
}

TEST_CASE("cli: each mistake gets a message that names it")
{
    CHECK(usage_error({"--scene", "sphere.json", "--output", "out.png"}).empty());

    CHECK(contains(usage_error({}), "--scene is required"));
    CHECK(contains(usage_error({"--scene", "sphere.json"}), "--output is required"));
    CHECK(contains(usage_error({"--scene", "sphere.json", "--bogus", "1"}),
                   "unknown option '--bogus'"));
    CHECK(contains(usage_error({"64", "out.png"}), "unexpected argument '64'"));
    CHECK(contains(usage_error({"--output", "out.png", "--scene"}), "missing value for --scene"));

    CHECK(contains(usage_error({"--scene", "teapot", "--output", "out.png"}),
                   "unsupported scene file 'teapot'; the scene file must end in .json"));

    const std::string unknown_integrator =
        usage_error({"--scene", "sphere.json", "--output", "out.png", "--integrator", "magic"});
    CHECK(contains(unknown_integrator, "unknown integrator 'magic'"));
    CHECK(contains(unknown_integrator, "ambient, normals"));

    CHECK(contains(usage_error({"--scene", "sphere.json", "--output", "out.jpg"}),
                   "unsupported output format '.jpg'"));
    CHECK(contains(usage_error({"--scene", "sphere.json", "--output", "out"}),
                   "unsupported output format ''"));
}

TEST_CASE("cli: an image side must be a whole number from 1 to 4096")
{
    for (const std::string_view side : {"0", "-5", "4097", "abc", "12px", "1.5", "", " 8",
                                        "99999999999999999999"}) {
        for (const std::string_view option : {"--size", "--width", "--height"}) {
            const std::string message =
                usage_error({"--scene", "sphere.json", "--output", "out.png", option, side});
            CHECK(contains(message, std::string{option} + " must be an integer from 1 to 4096"));
        }
    }

    const auto width = [](std::string_view size) {
        return parse({"--scene", "sphere.json", "--output", "out.png", "--size", size})
            .render.width;
    };
    CHECK(width("1") == 1);
    CHECK(width("4096") == 4096);
}

TEST_CASE("cli: the mirror depth must be a whole number from 0 to 64")
{
    for (const std::string_view depth : {"-1", "65", "two", "1.5", "3x", ""}) {
        const std::string message =
            usage_error({"--scene", "sphere.json", "--output", "out.png", "--max-depth", depth});
        CHECK(contains(message, "--max-depth must be an integer from 0 to 64"));
    }

    const auto max_depth = [](std::string_view depth) {
        return parse({"--scene", "sphere.json", "--output", "a.png", "--max-depth", depth})
            .integrator_options.max_depth;
    };
    CHECK(max_depth("0") == 0);
    CHECK(max_depth("64") == 64);
}

TEST_CASE("cli: the number of samples must be a square")
{
    for (const std::string option : {"--pixel-samples", "--light-samples"}) {
        const auto samples_error = [&](std::string_view samples) {
            return usage_error({"--scene", "sphere.json", "--output", "a.png", option, samples});
        };
        for (const std::string_view samples : {"2", "8", "15", "65535"}) {
            CHECK(contains(samples_error(samples), option + " must be a square number"));
        }
        for (const std::string_view samples : {"0", "-4", "65537", "four", ""}) {
            CHECK(contains(samples_error(samples), option + " must be an integer from 1 to 65536"));
        }
    }

    const CliOptions options = parse({"--scene", "sphere.json", "--output", "a.png",
                                      "--pixel-samples", "65536", "--light-samples", "64"});
    CHECK(options.render.samples_per_pixel == 65536);
    CHECK(options.integrator_options.light_samples == 64);
}

TEST_CASE("cli: the strategy is one of four")
{
    const auto strategy = [](std::string_view name) {
        return parse({"--scene", "sphere.json", "--output", "a.png", "--strategy", name})
            .integrator_options.path_strategy;
    };
    CHECK(strategy("uniform") == PathStrategy::uniform);
    CHECK(strategy("cosine") == PathStrategy::cosine);
    CHECK(strategy("lights") == PathStrategy::lights);
    CHECK(strategy("mis") == PathStrategy::mis);
    CHECK(usage_error({"--scene", "sphere.json", "--output", "a.png", "--strategy", "best"}) ==
          "unknown strategy 'best'; choose one of: uniform, cosine, lights, mis");
}

TEST_CASE("cli: the sampler is one of four")
{
    const auto sampler = [](std::string_view name) {
        return parse({"--scene", "sphere.json", "--output", "a.png", "--sampler", name})
            .render.pattern;
    };
    CHECK(sampler("grid") == SamplePattern::grid);
    CHECK(sampler("jittered") == SamplePattern::jittered);
    CHECK(sampler("random") == SamplePattern::random);
    CHECK(sampler("sobol") == SamplePattern::sobol);
    CHECK(usage_error({"--scene", "sphere.json", "--output", "a.png", "--sampler", "best"}) ==
          "unknown sampler 'best'; choose one of: grid, jittered, random, sobol");
}

TEST_CASE("cli: rays find what they hit with or without a tree")
{
    const auto use_bvh = [](std::string_view name) {
        return parse({"--scene", "sphere.json", "--output", "a.png", "--accel", name}).use_bvh;
    };
    CHECK(use_bvh("bvh"));
    CHECK(!use_bvh("none"));
    CHECK(usage_error({"--scene", "sphere.json", "--output", "a.png", "--accel", "best"}) ==
          "unknown accelerator 'best'; choose one of: bvh, none");
}

TEST_CASE("cli: the seed must be a whole number that is not negative")
{
    const auto seed_error = [](std::string_view seed) {
        return usage_error({"--scene", "sphere.json", "--output", "a.png", "--seed", seed});
    };
    for (const std::string_view seed : {"-1", "2147483648", "x", "1.5"}) {
        CHECK(contains(seed_error(seed), "--seed must be an integer from 0 to 2147483647"));
    }
    CHECK(parse({"--scene", "s.json", "--output", "a.png", "--seed", "7"}).render.seed == 7u);
}

TEST_CASE("cli: the number of threads must be a whole number from 1 to 256")
{
    const auto threads_error = [](std::string_view threads) {
        return usage_error({"--scene", "sphere.json", "--output", "a.png", "--threads", threads});
    };
    for (const std::string_view threads : {"0", "-1", "257", "all", "2.5", ""}) {
        CHECK(contains(threads_error(threads), "--threads must be an integer from 1 to 256"));
    }
    const auto threads = [](std::string_view count) {
        return parse({"--scene", "sphere.json", "--output", "a.png", "--threads", count})
            .render.threads;
    };
    CHECK(threads("1") == 1);
    CHECK(threads("256") == 256);
}

TEST_CASE("cli: help goes to standard output and succeeds")
{
    const RunResult result = run_program({"--help"});
    CHECK(result.status == 0);
    CHECK(result.out == usage());
    CHECK(contains(result.out, "Usage: lumentrace"));
    CHECK(result.err.empty());
}

TEST_CASE("cli: a wrong command line exits with status 2 and writes nothing")
{
    const std::filesystem::path image = test::output_path("never-written.png");
    std::filesystem::remove(image);

    const RunResult result =
        run_program({"--scene", "teapot", "--output", image.string(), "--size", "8"});
    CHECK(result.status == 2);
    CHECK(result.out.empty());
    CHECK(contains(result.err, "lumentrace: unsupported scene file 'teapot'"));
    CHECK(contains(result.err, "--help"));
    CHECK(!std::filesystem::exists(image));
}

TEST_CASE("cli: a scene file that cannot be used exits with status 1 and writes nothing")
{
    const std::filesystem::path image = test::output_path("no-scene.png");
    const std::filesystem::path scene = test::output_path("broken.json");
    std::filesystem::remove(image);
    test::write_file(scene, "{}");
    const RunResult broken =
        run_program({"--scene", scene.string(), "--output", image.string(), "--size", "8"});
    CHECK(broken.status == 1);
    CHECK(contains(broken.err, "broken.json: missing key 'version'"));
    CHECK(!contains(broken.err, "Rendering"));

    const RunResult missing =
        run_program({"--scene", "no-such.json", "--output", image.string(), "--size", "8"});
    CHECK(missing.status == 1);
    CHECK(contains(missing.err, "could not open no-such.json"));
    CHECK(!std::filesystem::exists(image));
}

TEST_CASE("cli: a render writes the image as a PNG file")
{
    const std::filesystem::path path = test::output_path("cli-shapes.PNG");
    std::filesystem::remove(path);
    const RunResult result =
        run_program({"--scene", shapes, "--size", "32", "--output", path.string()});
    REQUIRE(result.status == 0);
    CHECK(result.out.empty());
    CHECK(contains(result.err, "Rendering scene '" + shapes + "' at 32 x 32"));

    const Image image = render(load_scene(test::scene_path("shapes.json")), AmbientIntegrator{},
                               {.width = 32, .height = 32});
    CHECK(to_srgb8(read_png(path)) == to_srgb8(image));
}

TEST_CASE("cli: the size and the integrator reach the renderer")
{
    const std::filesystem::path image = test::output_path("cli-normals.png");
    std::filesystem::remove(image);

    const RunResult result = run_program({"--scene", sphere, "--integrator", "normals", "--width",
                                      "5", "--height", "3", "--output", image.string()});
    REQUIRE(result.status == 0);
    const Image written = read_png(image);
    REQUIRE(written.width() == 5);
    REQUIRE(written.height() == 3);

    // The centre pixel looks at the point of the sphere that faces +z: half red, half
    // green and all blue. Half is 188 on the sRGB curve.
    const std::vector<unsigned char> bytes = to_srgb8(written);
    const std::size_t center = (1 * 5 + 2) * 3;
    CHECK(bytes[center] == 188);
    CHECK(bytes[center + 1] == 188);
    CHECK(bytes[center + 2] == 255);
}

TEST_CASE("cli: the samples and the seed reach the renderer")
{
    const auto rendered = [](std::string_view samples, std::string_view seed) {
        const std::filesystem::path path = test::output_path("cli-samples.png");
        std::filesystem::remove(path);
        const RunResult result =
            run_program({"--scene", lights, "--size", "16", "--pixel-samples", samples, "--seed",
                     seed, "--output", path.string()});
        CHECK(result.status == 0);
        return test::read_file(path);
    };

    const Image image = render(
        load_scene(test::scene_path("lights.json")), WhittedIntegrator{5},
        {.width = 16, .height = 16, .samples_per_pixel = 4, .seed = 9});
    const std::filesystem::path expected = test::output_path("cli-samples-expected.png");
    write_png(expected, image);
    CHECK(rendered("4", "9") == test::read_file(expected));
    CHECK(rendered("4", "8") != test::read_file(expected));
}

TEST_CASE("cli: the sampler and the light samples reach the renderer")
{
    const std::string scene = test::scene_path("soft-shadows.json").string();
    const auto rendered = [&](std::string_view sampler, std::string_view light_samples) {
        const std::filesystem::path path = test::output_path("cli-sampler.png");
        std::filesystem::remove(path);
        const RunResult result = run_program({"--scene", scene, "--size", "32", "--pixel-samples",
                                              "4", "--light-samples", light_samples, "--sampler",
                                              sampler, "--output", path.string()});
        CHECK(result.status == 0);
        return test::read_file(path);
    };

    const Image image = render(load_scene(test::scene_path("soft-shadows.json")),
                               WhittedIntegrator{5, 9},
                               {.width = 32,
                                .height = 32,
                                .samples_per_pixel = 4,
                                .pattern = SamplePattern::grid});
    const std::filesystem::path expected = test::output_path("cli-sampler-expected.png");
    write_png(expected, image);
    CHECK(rendered("grid", "9") == test::read_file(expected));
    CHECK(rendered("jittered", "9") != test::read_file(expected));
    CHECK(rendered("grid", "4") != test::read_file(expected));
}

TEST_CASE("cli: the program says how many threads it rendered on")
{
    const std::filesystem::path path = test::output_path("cli-threads.png");
    const auto message = [&](std::initializer_list<std::string_view> threads) {
        std::vector<std::string_view> arguments{"--scene", sphere, "--size", "64", "--output"};
        const std::string output = path.string();
        arguments.push_back(output);
        arguments.insert(arguments.end(), threads);
        std::filesystem::remove(path);
        std::ostringstream out;
        std::ostringstream err;
        CHECK(run_cli(arguments, out, err) == 0);
        return err.str();
    };
    CHECK(contains(message({"--threads", "1"}), " s on 1 thread\n"));
    CHECK(contains(message({"--threads", "3"}), " s on 3 threads\n"));

    CHECK(contains(message({}), " s on " + std::to_string(hardware_threads()) + " thread"));
}

TEST_CASE("cli: the mirror depth reaches the integrator")
{
    const auto rendered = [](std::string_view depth) {
        const std::filesystem::path path = test::output_path("cli-depth.png");
        std::filesystem::remove(path);
        const RunResult result = run_program({"--scene", mirror, "--size", "16", "--max-depth",
                                              depth, "--output", path.string()});
        CHECK(result.status == 0);
        return test::read_file(path);
    };

    // Without any bounces the mirrors are gone.
    const Image image = render(load_scene(test::scene_path("mirror.json")), WhittedIntegrator{0},
                               {.width = 16, .height = 16});
    const std::filesystem::path expected = test::output_path("cli-depth-expected.png");
    write_png(expected, image);
    CHECK(rendered("0") == test::read_file(expected));
    CHECK(rendered("1") != test::read_file(expected));
}

TEST_CASE("cli: a missing output folder is reported before rendering")
{
    const std::filesystem::path folder = test::output_path("no-such-folder");
    const std::filesystem::path image = folder / "image.png";

    const RunResult result = run_program({"--scene", sphere, "--output", image.string()});
    CHECK(result.status == 1);
    CHECK(contains(result.err, "output folder does not exist"));
    CHECK(!contains(result.err, "Rendering"));
    CHECK(!std::filesystem::exists(folder));
}
