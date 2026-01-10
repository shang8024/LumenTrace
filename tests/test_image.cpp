#include "support.h"

#include "io/ppm.h"
#include "render/image.h"

#include <filesystem>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace lt;

namespace {

// Whether reading a file with these contents fails with a runtime_error
// that names the file.
bool read_is_rejected(std::string_view name, const std::string& contents)
{
    const std::filesystem::path path = test::output_path(name);
    test::write_file(path, contents);
    try {
        static_cast<void>(read_ppm(path));
    } catch (const std::runtime_error& error) {
        return std::string_view{error.what()}.find(name) != std::string_view::npos;
    }
    return false;
}

}  // namespace

TEST_CASE("image: both sides must be at least one pixel")
{
    CHECK_THROWS_AS(Image(0, 4), std::invalid_argument);
    CHECK_THROWS_AS(Image(4, 0), std::invalid_argument);
    CHECK_THROWS_AS(Image(-1, 4), std::invalid_argument);
}

TEST_CASE("image: starts black and keeps rows from the top down")
{
    Image image(2, 2);
    CHECK(image.width() == 2);
    CHECK(image.height() == 2);
    CHECK(to_rgb8(image) == std::vector<unsigned char>(12, 0));

    image.at(1, 0) = {1, 0, 0};  // Top right.
    image.at(0, 1) = {0, 0, 1};  // Bottom left.
    const std::vector<unsigned char> expected{0, 0, 0, 255, 0, 0, 0, 0, 255, 0, 0, 0};
    CHECK(to_rgb8(image) == expected);
}

TEST_CASE("image: channels are clamped and rounded to bytes")
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    Image image(3, 1);
    image.at(0, 0) = {-0.5, 0.0, 0.25};
    image.at(1, 0) = {0.5, 1.0, 2.0};
    image.at(2, 0) = {nan, test::infinity, -test::infinity};

    const std::vector<unsigned char> expected{0, 0, 64, 128, 255, 255, 0, 0, 0};
    CHECK(to_rgb8(image) == expected);
}

TEST_CASE("image: pixels without a finite value are counted")
{
    Image image(2, 2);
    CHECK(count_non_finite(image) == 0);

    image.at(0, 0) = {test::infinity, test::infinity, 0.0};  // One pixel, not two.
    image.at(1, 1) = {0.0, std::numeric_limits<double>::quiet_NaN(), 0.0};
    CHECK(count_non_finite(image) == 2);
}

TEST_CASE("ppm: a written image reads back the same")
{
    Image image(3, 2);
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            image.at(x, y) = {x / 2.0, y / 1.0, (x + y) / 3.0};
        }
    }

    const std::filesystem::path path = test::output_path("round-trip.ppm");
    write_ppm(path, image);
    const Image loaded = read_ppm(path);
    REQUIRE(loaded.width() == 3);
    REQUIRE(loaded.height() == 2);
    CHECK(to_rgb8(loaded) == to_rgb8(image));

    // The header is three short lines and the pixels follow at once.
    const std::string bytes = test::read_file(path);
    const std::string header = "P6\n3 2\n255\n";
    CHECK(bytes.starts_with(header));
    CHECK(bytes.size() == header.size() + 3 * 2 * 3);
}

TEST_CASE("ppm: header comments and any white space are accepted")
{
    const std::filesystem::path path = test::output_path("by-hand.ppm");
    test::write_file(path, std::string{"P6 # made by hand\n2\t1\r\n# two pixels\n255\n"} +
                               "\x01\x02\x03\xff\xfe\xfd");

    const Image image = read_ppm(path);
    REQUIRE(image.width() == 2);
    REQUIRE(image.height() == 1);
    const std::vector<unsigned char> expected{1, 2, 3, 255, 254, 253};
    CHECK(to_rgb8(image) == expected);
}

TEST_CASE("ppm: files that are not 8-bit binary PPM are rejected")
{
    CHECK(read_is_rejected("empty.ppm", ""));
    CHECK(read_is_rejected("text.ppm", "P3\n1 1\n255\n0 0 0\n"));
    CHECK(read_is_rejected("no-size.ppm", "P6\nwide 2\n255\nabcdef"));
    CHECK(read_is_rejected("zero-width.ppm", "P6\n0 1\n255\n"));
    CHECK(read_is_rejected("deep.ppm", "P6\n1 1\n65535\nabcdef"));
    CHECK(read_is_rejected("short.ppm", "P6\n2 2\n255\nabc"));
    CHECK(read_is_rejected("no-pixels.ppm", "P6\n1 1\n255"));
}

TEST_CASE("ppm: a file that cannot be opened is an error")
{
    const std::filesystem::path missing = test::output_path("no-such-folder") / "image.ppm";
    CHECK_THROWS_AS(read_ppm(missing), std::runtime_error);
    CHECK_THROWS_AS(write_ppm(missing, Image(1, 1)), std::runtime_error);
    CHECK(!std::filesystem::exists(missing));
}
