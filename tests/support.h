#pragma once

#include "check.h"

#include "core/image.h"
#include "core/sampler.h"
#include "core/vec.h"
#include "render/integrator.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <string_view>

namespace test {

using lt::infinity;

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

}  // namespace test

// The colour's channels must be the three values given after it.
#define CHECK_COLOR(actual, ...) \
    test::expect_color((actual), lt::Color{__VA_ARGS__}, __FILE__, __LINE__)
