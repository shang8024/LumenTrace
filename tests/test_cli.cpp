#include "support.h"

#include "app/cli.h"
#include "io/png.h"
#include "io/ppm.h"
#include "io/scene_file.h"
#include "render/integrator.h"
#include "render/renderer.h"
#include "scene/presets.h"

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

Options parse(Arguments arguments)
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

struct RunResult {
    int status;
    std::string out;
    std::string err;
};

RunResult run_cli(Arguments arguments)
{
    std::ostringstream out;
    std::ostringstream err;
    const int status = run(as_span(arguments), out, err);
    return {status, out.str(), err.str()};
}

}  // namespace

TEST_CASE("cli: a scene and an output file are enough")
{
    const Options options = parse({"--scene", "sphere", "--output", "out.ppm"});
    CHECK(!options.help);
    CHECK(options.scene == "sphere");
    CHECK(options.integrator == "whitted");
    CHECK(options.max_depth == 5);
    CHECK(options.output == std::filesystem::path{"out.ppm"});
    CHECK(options.width == 512);
    CHECK(options.height == 512);
    CHECK(options.samples == 1);
    CHECK(options.light_samples == 16);
    CHECK(options.sampler == "jittered");
    CHECK(options.seed == 0);
    CHECK(!options.threads.has_value());
}

TEST_CASE("cli: the image size can be set as a whole or one side at a time")
{
    const Options square = parse({"--scene", "shapes", "--output", "a.ppm", "--size", "64"});
    CHECK(square.width == 64);
    CHECK(square.height == 64);

    const Options wide =
        parse({"--width", "320", "--height", "200", "--output", "a.ppm", "--scene", "shapes"});
    CHECK(wide.width == 320);
    CHECK(wide.height == 200);

    // A later option replaces an earlier one.
    const Options replaced =
        parse({"--scene", "shapes", "--output", "a.ppm", "--size", "64", "--height", "48"});
    CHECK(replaced.width == 64);
    CHECK(replaced.height == 48);
}

TEST_CASE("cli: the integrator and the file name's letter case are free")
{
    const Options options =
        parse({"--scene", "sphere", "--integrator", "normals", "--output", "OUT.PPM"});
    CHECK(options.integrator == "normals");
    CHECK(options.output == std::filesystem::path{"OUT.PPM"});
    CHECK(usage_error({"--scene", "sphere", "--output", "Out.Png"}).empty());
}

TEST_CASE("cli: asking for help needs nothing else")
{
    CHECK(parse({"--help"}).help);
    CHECK(parse({"-h"}).help);
    CHECK(parse({"--size", "64", "--help"}).help);
}

TEST_CASE("cli: each mistake gets a message that names it")
{
    CHECK(usage_error({"--scene", "sphere", "--output", "out.ppm"}).empty());

    CHECK(contains(usage_error({}), "--scene is required"));
    CHECK(contains(usage_error({"--scene", "sphere"}), "--output is required"));
    CHECK(contains(usage_error({"--scene", "sphere", "--bogus", "1"}), "unknown option '--bogus'"));
    CHECK(contains(usage_error({"64", "out.ppm"}), "unexpected argument '64'"));
    CHECK(contains(usage_error({"--output", "out.ppm", "--scene"}), "missing value for --scene"));

    const std::string unknown_scene = usage_error({"--scene", "teapot", "--output", "out.ppm"});
    CHECK(contains(unknown_scene, "unknown scene 'teapot'"));
    CHECK(contains(unknown_scene, "sphere, shapes"));

    const std::string unknown_integrator =
        usage_error({"--scene", "sphere", "--output", "out.ppm", "--integrator", "magic"});
    CHECK(contains(unknown_integrator, "unknown integrator 'magic'"));
    CHECK(contains(unknown_integrator, "ambient, normals"));

    CHECK(contains(usage_error({"--scene", "sphere", "--output", "out.jpg"}),
                   "unsupported output format '.jpg'"));
    CHECK(contains(usage_error({"--scene", "sphere", "--output", "out"}),
                   "unsupported output format ''"));
}

TEST_CASE("cli: an image side must be a whole number from 1 to 4096")
{
    for (const std::string_view side : {"0", "-5", "4097", "abc", "12px", "1.5", "", " 8",
                                        "99999999999999999999"}) {
        for (const std::string_view option : {"--size", "--width", "--height"}) {
            const std::string message =
                usage_error({"--scene", "sphere", "--output", "out.ppm", option, side});
            CHECK(contains(message, std::string{option} + " must be an integer from 1 to 4096"));
        }
    }

    CHECK(parse({"--scene", "sphere", "--output", "out.ppm", "--size", "1"}).width == 1);
    CHECK(parse({"--scene", "sphere", "--output", "out.ppm", "--size", "4096"}).width == 4096);
}

TEST_CASE("cli: the mirror depth must be a whole number from 0 to 64")
{
    for (const std::string_view depth : {"-1", "65", "two", "1.5", "3x", ""}) {
        const std::string message =
            usage_error({"--scene", "sphere", "--output", "out.ppm", "--max-depth", depth});
        CHECK(contains(message, "--max-depth must be an integer from 0 to 64"));
    }

    CHECK(parse({"--scene", "sphere", "--output", "a.ppm", "--max-depth", "0"}).max_depth == 0);
    CHECK(parse({"--scene", "sphere", "--output", "a.ppm", "--max-depth", "64"}).max_depth == 64);
}

TEST_CASE("cli: the number of samples must be a square")
{
    for (const std::string option : {"--samples", "--light-samples"}) {
        const auto samples_error = [&](std::string_view samples) {
            return usage_error({"--scene", "sphere", "--output", "a.png", option, samples});
        };
        for (const std::string_view samples : {"2", "8", "15", "65535"}) {
            CHECK(contains(samples_error(samples), option + " must be a square number"));
        }
        for (const std::string_view samples : {"0", "-4", "65537", "four", ""}) {
            CHECK(contains(samples_error(samples), option + " must be an integer from 1 to 65536"));
        }
    }

    const Options options = parse({"--scene", "sphere", "--output", "a.png", "--samples", "65536",
                                   "--light-samples", "64"});
    CHECK(options.samples == 65536);
    CHECK(options.light_samples == 64);
}

TEST_CASE("cli: the sampler is one of three")
{
    const auto sampler = [](std::string_view name) {
        return parse({"--scene", "sphere", "--output", "a.png", "--sampler", name}).sampler;
    };
    CHECK(sampler("regular") == "regular");
    CHECK(sampler("jittered") == "jittered");
    CHECK(sampler("random") == "random");
    CHECK(usage_error({"--scene", "sphere", "--output", "a.png", "--sampler", "best"}) ==
          "unknown sampler 'best'; choose one of: regular, jittered, random");
}

TEST_CASE("cli: the seed must be a whole number that is not negative")
{
    const auto seed_error = [](std::string_view seed) {
        return usage_error({"--scene", "sphere", "--output", "a.png", "--seed", seed});
    };
    for (const std::string_view seed : {"-1", "2147483648", "x", "1.5"}) {
        CHECK(contains(seed_error(seed), "--seed must be an integer from 0 to 2147483647"));
    }
    CHECK(parse({"--scene", "sphere", "--output", "a.png", "--seed", "7"}).seed == 7);
}

TEST_CASE("cli: the number of threads must be a whole number from 1 to 256")
{
    const auto threads_error = [](std::string_view threads) {
        return usage_error({"--scene", "sphere", "--output", "a.png", "--threads", threads});
    };
    for (const std::string_view threads : {"0", "-1", "257", "all", "2.5", ""}) {
        CHECK(contains(threads_error(threads), "--threads must be an integer from 1 to 256"));
    }
    CHECK(parse({"--scene", "sphere", "--output", "a.png", "--threads", "1"}).threads == 1);
    CHECK(parse({"--scene", "sphere", "--output", "a.png", "--threads", "256"}).threads == 256);
}

TEST_CASE("cli: help goes to standard output and succeeds")
{
    const RunResult result = run_cli({"--help"});
    CHECK(result.status == 0);
    CHECK(result.out == usage());
    CHECK(contains(result.out, "Usage: lumentrace"));
    CHECK(result.err.empty());
}

TEST_CASE("cli: a wrong command line exits with status 2 and writes nothing")
{
    const std::filesystem::path image = test::output_path("never-written.ppm");
    std::filesystem::remove(image);

    const RunResult result =
        run_cli({"--scene", "teapot", "--output", image.string(), "--size", "8"});
    CHECK(result.status == 2);
    CHECK(result.out.empty());
    CHECK(contains(result.err, "lumentrace: unknown scene 'teapot'"));
    CHECK(contains(result.err, "--help"));
    CHECK(!std::filesystem::exists(image));
}

TEST_CASE("cli: a render writes the same file as the reference image")
{
    const std::filesystem::path image = test::output_path("cli-sphere-64.ppm");
    std::filesystem::remove(image);

    const RunResult result =
        run_cli({"--scene", "sphere", "--size", "64", "--output", image.string()});
    CHECK(result.status == 0);
    CHECK(result.out.empty());
    CHECK(contains(result.err, "Rendering scene 'sphere' at 64 x 64"));
    REQUIRE(std::filesystem::exists(image));
    CHECK(test::read_file(image) == test::read_file(test::golden_path("sphere-64.ppm")));
}

TEST_CASE("cli: a scene is lit in full unless told otherwise")
{
    const std::filesystem::path image = test::output_path("cli-mirror-64.ppm");
    std::filesystem::remove(image);
    const RunResult result =
        run_cli({"--scene", "mirror", "--size", "64", "--output", image.string()});
    CHECK(result.status == 0);
    CHECK(test::read_file(image) == test::read_file(test::golden_path("mirror-whitted-64.ppm")));
}

TEST_CASE("cli: a scene can come from a file")
{
    const std::filesystem::path image = test::output_path("cli-scene-file.ppm");
    std::filesystem::remove(image);
    const RunResult result =
        run_cli({"--scene", test::scene_path("shapes.json").string(), "--size", "64", "--output",
                 image.string()});
    CHECK(result.status == 0);
    CHECK(test::read_file(image) == test::read_file(test::golden_path("shapes-64.ppm")));

    CHECK(usage_error({"--scene", "Any.JSON", "--output", "out.png"}).empty());
}

TEST_CASE("cli: a scene file that cannot be used exits with status 1 and writes nothing")
{
    const std::filesystem::path image = test::output_path("no-scene.ppm");
    const std::filesystem::path scene = test::output_path("broken.json");
    std::filesystem::remove(image);
    test::write_file(scene, "{}");
    const RunResult broken =
        run_cli({"--scene", scene.string(), "--output", image.string(), "--size", "8"});
    CHECK(broken.status == 1);
    CHECK(contains(broken.err, "broken.json: missing key 'version'"));
    CHECK(!contains(broken.err, "Rendering"));

    const RunResult missing =
        run_cli({"--scene", "no-such.json", "--output", image.string(), "--size", "8"});
    CHECK(missing.status == 1);
    CHECK(contains(missing.err, "could not open no-such.json"));
    CHECK(!std::filesystem::exists(image));
}

TEST_CASE("cli: the output file's name decides its format")
{
    const std::filesystem::path path = test::output_path("cli-shapes.PNG");
    std::filesystem::remove(path);
    const RunResult result =
        run_cli({"--scene", "shapes", "--size", "32", "--output", path.string()});
    REQUIRE(result.status == 0);

    const Image image =
        render(make_scene("shapes"), AmbientIntegrator{}, {.width = 32, .height = 32});
    CHECK(to_srgb8(read_png(path)) == to_srgb8(image));
}

TEST_CASE("cli: the size and the integrator reach the renderer")
{
    const std::filesystem::path image = test::output_path("cli-normals.ppm");
    std::filesystem::remove(image);

    const RunResult result = run_cli({"--scene", "sphere", "--integrator", "normals", "--width",
                                      "5", "--height", "3", "--output", image.string()});
    REQUIRE(result.status == 0);
    const Image written = read_ppm(image);
    REQUIRE(written.width() == 5);
    REQUIRE(written.height() == 3);

    // The centre pixel looks at the point of the sphere that faces +z.
    const std::vector<unsigned char> bytes = to_rgb8(written);
    const std::size_t center = (1 * 5 + 2) * 3;
    CHECK(bytes[center] == 128);
    CHECK(bytes[center + 1] == 128);
    CHECK(bytes[center + 2] == 255);
}

TEST_CASE("cli: the samples and the seed reach the renderer")
{
    const auto rendered = [](std::string_view samples, std::string_view seed) {
        const std::filesystem::path path = test::output_path("cli-samples.ppm");
        std::filesystem::remove(path);
        const RunResult result = run_cli({"--scene", "lights", "--size", "16", "--samples", samples,
                                          "--seed", seed, "--output", path.string()});
        CHECK(result.status == 0);
        return test::read_file(path);
    };

    const Image image = render(
        make_scene("lights"), WhittedIntegrator{5},
        {.width = 16, .height = 16, .samples_per_pixel = 4, .seed = 9});
    const std::filesystem::path expected = test::output_path("cli-samples-expected.ppm");
    write_ppm(expected, image);
    CHECK(rendered("4", "9") == test::read_file(expected));
    CHECK(rendered("4", "8") != test::read_file(expected));
}

TEST_CASE("cli: the sampler and the light samples reach the renderer")
{
    const std::string scene = test::scene_path("soft-shadows.json").string();
    const auto rendered = [&](std::string_view sampler, std::string_view light_samples) {
        const std::filesystem::path path = test::output_path("cli-sampler.ppm");
        std::filesystem::remove(path);
        const RunResult result = run_cli({"--scene", scene, "--size", "32", "--samples", "4",
                                          "--sampler", sampler, "--light-samples", light_samples,
                                          "--output", path.string()});
        CHECK(result.status == 0);
        return test::read_file(path);
    };

    const Image image = render(load_scene(test::scene_path("soft-shadows.json")),
                               WhittedIntegrator{5, 9},
                               {.width = 32,
                                .height = 32,
                                .samples_per_pixel = 4,
                                .pattern = SamplePattern::regular});
    const std::filesystem::path expected = test::output_path("cli-sampler-expected.ppm");
    write_ppm(expected, image);
    CHECK(rendered("regular", "9") == test::read_file(expected));
    CHECK(rendered("jittered", "9") != test::read_file(expected));
    CHECK(rendered("regular", "4") != test::read_file(expected));
}

TEST_CASE("cli: the program says how many threads it rendered on")
{
    const std::filesystem::path path = test::output_path("cli-threads.ppm");
    const auto message = [&](std::initializer_list<std::string_view> threads) {
        std::vector<std::string_view> arguments{"--scene", "sphere", "--size", "64", "--output"};
        const std::string output = path.string();
        arguments.push_back(output);
        arguments.insert(arguments.end(), threads);
        std::filesystem::remove(path);
        std::ostringstream out;
        std::ostringstream err;
        CHECK(run(arguments, out, err) == 0);
        CHECK(test::read_file(path) == test::read_file(test::golden_path("sphere-64.ppm")));
        return err.str();
    };
    CHECK(contains(message({"--threads", "1"}), " s on 1 thread\n"));
    CHECK(contains(message({"--threads", "3"}), " s on 3 threads\n"));

    const int processor_threads =
        std::clamp(static_cast<int>(std::thread::hardware_concurrency()), 1, 256);
    CHECK(contains(message({}), " s on " + std::to_string(processor_threads) + " thread"));
}

TEST_CASE("cli: the mirror depth reaches the integrator")
{
    const auto rendered = [](std::string_view integrator, std::string_view depth) {
        const std::filesystem::path image = test::output_path("cli-depth.ppm");
        std::filesystem::remove(image);
        const RunResult result =
            run_cli({"--scene", "mirror", "--size", "16", "--integrator", integrator,
                     "--max-depth", depth, "--output", image.string()});
        CHECK(result.status == 0);
        return test::read_file(image);
    };

    // Without any bounces the mirrors are gone.
    const std::string no_mirrors = rendered("phong", "5");
    CHECK(!no_mirrors.empty());
    CHECK(rendered("whitted", "0") == no_mirrors);
    CHECK(rendered("whitted", "1") != no_mirrors);
}

TEST_CASE("cli: a missing output folder is reported before rendering")
{
    const std::filesystem::path folder = test::output_path("no-such-folder");
    const std::filesystem::path image = folder / "image.ppm";

    const RunResult result = run_cli({"--scene", "sphere", "--output", image.string()});
    CHECK(result.status == 1);
    CHECK(contains(result.err, "output folder does not exist"));
    CHECK(!contains(result.err, "Rendering"));
    CHECK(!std::filesystem::exists(folder));
}
