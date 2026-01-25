// The render test: this program's picture of each scene file must look like the one that
// Blender made of it, tests/reference/NAME.png. tools/blender_reference.py makes those
// pictures, and says how Blender is set up to light a scene the way this program does.

#include "support.h"

#include "io/image_file.h"
#include "io/scene_file.h"
#include "render/renderer.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <initializer_list>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

using namespace lt;

namespace {

// As in tools/blender_reference.py.
constexpr int max_depth = 10;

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
// glass. README.md says what they are.
struct Limit {
    std::string_view scene;
    Difference most;
};
constexpr Limit limits[] = {
    {"depth-of-field", {0.0080, 0.001}},
    {"glass", {0.0030, 0.002}},
    {"lights", {0.0005, 0.001}},
    {"maps", {0.0065, 0.001}},
    {"mirror", {0.0012, 0.001}},
    {"primitives", {0.0005, 0.001}},
    {"shapes", {0.0005, 0.001}},
    {"soft-shadows", {0.0020, 0.001}},
    {"sphere", {0.0005, 0.001}},
    {"textures", {0.0035, 0.001}},
};

// The reference holds the bytes of its file as they are, from 0 to 1.
Difference compare(const Image& ours, const Image& reference)
{
    const std::vector<unsigned char> bytes = to_srgb8(ours);
    double total = 0.0;
    std::size_t far_off_pixels = 0;
    std::size_t index = 0;
    for (int y = 0; y < reference.height(); ++y) {
        for (int x = 0; x < reference.width(); ++x) {
            const Color& expected = reference.at(x, y);
            double worst = 0.0;
            for (const double channel : {expected.r, expected.g, expected.b}) {
                worst = std::max(worst, std::abs(bytes[index++] / 255.0 - channel));
            }
            total += worst;
            far_off_pixels += worst > far_off ? 1 : 0;
        }
    }

    const double pixels = static_cast<double>(reference.width()) * reference.height();
    return {total / pixels, static_cast<double>(far_off_pixels) / pixels};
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

        const Scene scene = load_scene(entry.path());
        const Image image = render(scene, WhittedIntegrator(max_depth),
                                   {.width = reference.width(),
                                    .height = reference.height(),
                                    .samples_per_pixel = 64,
                                    .threads = threads});

        const Difference difference = compare(image, reference);
        if (difference.mean > limit->most.mean ||
            difference.far_off_share > limit->most.far_off_share) {
            const std::filesystem::path ours = test::output_path("reference-" + name + ".png");
            write_png(ours, image);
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
