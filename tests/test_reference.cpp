// The render test: this program's picture of each scene file must look like the one that
// Blender made of it, tests/reference/NAME.png. tools/blender_reference.py makes those
// pictures, and says how Blender is set up to light a scene the way this program does.

#include "support.h"

#include "io/image_file.h"
#include "io/scene_file.h"
#include "render/integrator.h"
#include "render/renderer.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iterator>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>

using namespace lt;

namespace {

// As in tools/blender_reference.py.
constexpr int max_depth = 10;

// How a scene is rendered and compared.
struct Method {
    std::string_view integrator;
    int samples_per_pixel;
    SamplePattern pattern;
    int block;  // Each block of so many by so many pixels counts as one, their mean.
};
constexpr Method whitted{"whitted", 64, SamplePattern::jittered, 1};

// A path-traced picture has noise that would hide what matters. The mean of 16 pixels has
// little of it.
constexpr Method path_traced{"path", 256, SamplePattern::sobol, 4};

// A pixel differs by as much as its channel that differs most, on the sRGB curve from 0
// to 1. Two pictures are alike if the mean of that is small and few pixels are far off.
constexpr double far_off = 0.05;

struct Difference {
    double mean = 0.0;
    double far_off_share = 0.0;  // Of all the pixels.
};

// What a scene's picture may differ by: about twice what it does today, and no less than
// 0.0005 and 0.1%. That leaves room for the noise of both renderers, which is most of the
// difference, and for the two places where the programs go different ways, in maps and in
// glass. docs/testing.md says what they are.
struct Limit {
    std::string_view scene;
    Method method;
    Difference most;
};
constexpr Limit limits[] = {
    {"christmas", path_traced, {0.0080, 0.001}},
    {"cornell", path_traced, {0.0050, 0.001}},
    {"highlights", path_traced, {0.0040, 0.001}},
    {"depth-of-field", whitted, {0.0080, 0.001}},
    {"glass", whitted, {0.0030, 0.002}},
    {"lights", whitted, {0.0005, 0.001}},
    {"maps", whitted, {0.0065, 0.001}},
    {"mirror", whitted, {0.0012, 0.001}},
    {"primitives", whitted, {0.0005, 0.001}},
    {"shapes", whitted, {0.0005, 0.001}},
    {"soft-shadows", whitted, {0.0020, 0.001}},
    {"sphere", whitted, {0.0005, 0.001}},
    {"textures", whitted, {0.0035, 0.001}},
};

// The picture with each block of side x side pixels as one pixel, their mean.
Image in_blocks(const Image& picture, int side)
{
    Image blocks(picture.width() / side, picture.height() / side);
    for (int y = 0; y < blocks.height(); ++y) {
        for (int x = 0; x < blocks.width(); ++x) {
            Color total;
            for (int i = 0; i < side * side; ++i) {
                total += picture.at(x * side + i % side, y * side + i / side);
            }
            blocks.at(x, y) = total * (1.0 / (side * side));
        }
    }
    return blocks;
}

// Both hold the bytes of their files as they are, from 0 to 1.
Difference compare(const Image& ours, const Image& reference)
{
    double total = 0.0;
    int far_off_pixels = 0;
    for (int y = 0; y < reference.height(); ++y) {
        for (int x = 0; x < reference.width(); ++x) {
            const Color& actual = ours.at(x, y);
            const Color& expected = reference.at(x, y);
            const double worst =
                std::max({std::abs(actual.r - expected.r), std::abs(actual.g - expected.g),
                          std::abs(actual.b - expected.b)});
            total += worst;
            far_off_pixels += worst > far_off ? 1 : 0;
        }
    }

    const double pixels = static_cast<double>(reference.width()) * reference.height();
    return {total / pixels, far_off_pixels / pixels};
}

}  // namespace

TEST_CASE("reference: every scene looks as it does in Blender")
{
    const std::filesystem::path references{LUMENTRACE_REFERENCE_DIR};
    const int threads = static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));

    for (const auto& entry : std::filesystem::directory_iterator(test::scene_path(""))) {
        if (entry.path().extension() != ".json") {
            continue;
        }

        // A new scene needs a picture from Blender and a line in the table above.
        const std::string name = entry.path().stem().string();
        const auto limit = std::find_if(std::begin(limits), std::end(limits),
                                        [&](const Limit& one) { return one.scene == name; });
        if (limit == std::end(limits)) {
            check::fail(__FILE__, __LINE__, name + ": the scene has no limits");
            continue;
        }
        const Image reference = read_png(references / (name + ".png"), ColorEncoding::linear);

        const Method& method = limit->method;
        Scene scene = load_scene(entry.path());
        scene.build_bvh();
        const std::unique_ptr<Integrator> integrator =
            make_integrator(method.integrator, {.max_depth = max_depth});
        const std::filesystem::path ours = test::output_path("reference-" + name + ".png");
        write_png(ours, render(scene, *integrator,
                               {.width = reference.width(),
                                .height = reference.height(),
                                .samples_per_pixel = method.samples_per_pixel,
                                .pattern = method.pattern,
                                .threads = threads}));
        const Image image = read_png(ours, ColorEncoding::linear);

        const Difference difference =
            compare(in_blocks(image, method.block), in_blocks(reference, method.block));
        if (difference.mean > limit->most.mean ||
            difference.far_off_share > limit->most.far_off_share) {
            std::ostringstream message;
            message << name << ": the mean difference is " << difference.mean << " (at most "
                    << limit->most.mean << "), and " << 100.0 * difference.far_off_share
                    << "% of the pixels are more than " << far_off << " off (at most "
                    << 100.0 * limit->most.far_off_share << "%). This program's picture is "
                    << ours.string();
            check::fail(__FILE__, __LINE__, message.str());
        }
    }
}
