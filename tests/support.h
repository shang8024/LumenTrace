#pragma once

#include "check.h"

#include "image/image.h"
#include "io/ppm.h"
#include "math/color.h"
#include "math/vec3.h"
#include "render/integrator.h"
#include "sampling/sampler.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace test {

inline constexpr double infinity = std::numeric_limits<double>::infinity();

inline bool same_pixels(const lt::Image& a, const lt::Image& b)
{
    if (a.width() != b.width() || a.height() != b.height()) {
        return false;
    }
    for (int y = 0; y < a.height(); ++y) {
        for (int x = 0; x < a.width(); ++x) {
            const lt::Color p = a.at(x, y);
            const lt::Color q = b.at(x, y);
            if (p.r != q.r || p.g != q.g || p.b != q.b) {
                return false;
            }
        }
    }
    return true;
}

// What an integrator sees along a ray, with the same samples every time.
inline lt::Color seen(const lt::Integrator& integrator, const lt::Scene& scene, const lt::Ray& ray)
{
    lt::Sampler sampler(lt::SamplePattern::jittered, 1);
    return integrator.radiance(scene, ray, sampler);
}

inline bool nearly_equal(lt::Vec3 a, lt::Vec3 b, double tolerance)
{
    return std::abs(a.x - b.x) <= tolerance && std::abs(a.y - b.y) <= tolerance &&
           std::abs(a.z - b.z) <= tolerance;
}

inline void expect_color(lt::Color actual, lt::Color expected, const char* file, int line)
{
    const double tolerance = 1e-12;
    const bool same = std::abs(actual.r - expected.r) <= tolerance &&
                      std::abs(actual.g - expected.g) <= tolerance &&
                      std::abs(actual.b - expected.b) <= tolerance;
    if (!same) {
        std::ostringstream message;
        message << "colour is (" << actual.r << ", " << actual.g << ", " << actual.b
                << "), expected (" << expected.r << ", " << expected.g << ", " << expected.b << ")";
        check::fail(file, line, message.str());
    }
}

// A reference image checked into tests/golden.
inline std::filesystem::path golden_path(std::string_view name)
{
    return std::filesystem::path{LUMENTRACE_GOLDEN_DIR} / name;
}

// A file in the scenes folder.
inline std::filesystem::path scene_path(std::string_view name)
{
    return std::filesystem::path{LUMENTRACE_SCENE_DIR} / name;
}

// A scratch file inside the build folder.
inline std::filesystem::path output_path(std::string_view name)
{
    const std::filesystem::path folder{LUMENTRACE_TEST_OUTPUT_DIR};
    std::filesystem::create_directories(folder);
    return folder / name;
}

// The whole file as bytes. A file that cannot be opened reads as empty.
inline std::string read_file(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

inline void write_file(const std::filesystem::path& path, const std::string& contents)
{
    std::ofstream output(path, std::ios::binary);
    output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
}

struct ImageDifference {
    std::size_t differing_pixels = 0;
    int largest_channel_difference = 0;  // In 8-bit steps.
};

// Both buffers hold three bytes per pixel and have the same size.
inline ImageDifference compare_rgb8(const std::vector<unsigned char>& actual,
                                    const std::vector<unsigned char>& expected)
{
    ImageDifference difference;
    for (std::size_t i = 0; i + 2 < actual.size(); i += 3) {
        int largest = 0;
        for (std::size_t channel = 0; channel < 3; ++channel) {
            largest = std::max(largest, std::abs(actual[i + channel] - expected[i + channel]));
        }
        if (largest != 0) {
            ++difference.differing_pixels;
        }
        difference.largest_channel_difference =
            std::max(difference.largest_channel_difference, largest);
    }
    return difference;
}

// Compare a render with a reference image. Up to allowed_pixels pixels may
// differ, each by at most allowed_step 8-bit steps. On failure the render is
// saved next to the other test output so the two can be looked at.
inline void expect_golden(const lt::Image& image, std::string_view golden_name,
                          std::size_t allowed_pixels, int allowed_step, const char* file, int line)
{
    const lt::Image golden = lt::read_ppm(golden_path(golden_name));
    if (golden.width() != image.width() || golden.height() != image.height()) {
        check::fail(file, line, "render and " + std::string{golden_name} + " differ in size");
        return;
    }

    const ImageDifference difference = compare_rgb8(lt::to_rgb8(image), lt::to_rgb8(golden));
    if (difference.differing_pixels > allowed_pixels ||
        difference.largest_channel_difference > allowed_step) {
        const std::filesystem::path saved = output_path("actual-" + std::string{golden_name});
        lt::write_ppm(saved, image);
        std::ostringstream message;
        message << "render differs from " << golden_name << ": " << difference.differing_pixels
                << " pixels, largest step " << difference.largest_channel_difference
                << "; saved as " << saved.string();
        check::fail(file, line, message.str());
    }
}

}  // namespace test

// The colour's channels must be the three values given after it.
#define CHECK_COLOR(actual, ...) \
    test::expect_color((actual), lt::Color{__VA_ARGS__}, __FILE__, __LINE__)

// The render must equal the reference image byte for byte.
#define CHECK_GOLDEN(image, golden_name) \
    test::expect_golden((image), (golden_name), 0, 0, __FILE__, __LINE__)
