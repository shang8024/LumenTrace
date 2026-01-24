#include "support.h"

#include "image/image.h"
#include "image/srgb.h"
#include "io/files.h"
#include "io/image_file.h"
#include "io/png.h"
#include "io/ppm.h"

#include <filesystem>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace lt;

namespace {

// Whether reading a file with these contents fails with a runtime_error
// that names the file.
bool is_rejected(Image (*read)(const std::filesystem::path&), std::string_view name,
                 const std::string& contents)
{
    const std::filesystem::path path = test::output_path(name);
    test::write_file(path, contents);
    try {
        static_cast<void>(read(path));
    } catch (const std::runtime_error& error) {
        return std::string_view{error.what()}.find(name) != std::string_view::npos;
    }
    return false;
}

// A PNG file of 2 x 2 pixels with an alpha channel, made by another program.
// The top row is red and a darker green. The bottom row is a blue that is
// fully transparent and white.
std::string small_png()
{
    const unsigned char bytes[] = {
        0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44,
        0x52, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x02, 0x08, 0x06, 0x00, 0x00, 0x00, 0x72,
        0xb6, 0x0d, 0x24, 0x00, 0x00, 0x00, 0x1d, 0x49, 0x44, 0x41, 0x54, 0x78, 0x01, 0x01, 0x12,
        0x00, 0xed, 0xff, 0x00, 0xff, 0x00, 0x00, 0xff, 0x00, 0x80, 0x00, 0xff, 0x00, 0x00, 0x00,
        0xff, 0x00, 0xff, 0xff, 0xff, 0xff, 0x3e, 0xd9, 0x08, 0x79, 0x4d, 0x7f, 0x40, 0x77, 0x00,
        0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82,
    };
    return {std::begin(bytes), std::end(bytes)};
}

// A PNG file of one pixel with 16 bits per channel: 0x8080, 0x3333 and 0xffff.
std::string deep_png()
{
    const unsigned char bytes[] = {
        0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44,
        0x52, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x10, 0x02, 0x00, 0x00, 0x00, 0xc0,
        0xe7, 0x8f, 0x9d, 0x00, 0x00, 0x00, 0x0f, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0x68,
        0x68, 0x30, 0x36, 0xfe, 0xff, 0x1f, 0x00, 0x09, 0xe9, 0x03, 0x65, 0x3d, 0x3e, 0x1f, 0xec,
        0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82,
    };
    return {std::begin(bytes), std::end(bytes)};
}

Image read_png_colors(const std::filesystem::path& path)
{
    return read_png(path);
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

TEST_CASE("srgb: the curve goes through the standard's values")
{
    CHECK_NEAR(linear_to_srgb(0.0), 0.0, 0.0);
    CHECK_NEAR(linear_to_srgb(0.001), 0.01292, 1e-15);
    CHECK_NEAR(linear_to_srgb(0.18), 0.461356, 1e-6);
    CHECK_NEAR(linear_to_srgb(0.5), 0.735357, 1e-6);
    CHECK_NEAR(linear_to_srgb(1.0), 1.0, 1e-15);

    // Where the straight piece meets the curve there is no visible jump.
    CHECK_NEAR(linear_to_srgb(0.0031308), linear_to_srgb(0.0031309), 2e-6);
    CHECK_NEAR(srgb_to_linear(0.04045), srgb_to_linear(0.04046), 2e-6);
}

TEST_CASE("srgb: every byte survives the way to linear light and back")
{
    double previous = -1.0;
    for (int byte = 0; byte <= 255; ++byte) {
        const double linear = srgb_to_linear(byte / 255.0);
        CHECK(linear > previous);
        CHECK_NEAR(255.0 * linear_to_srgb(linear), byte, 1e-4);
        previous = linear;
    }
    CHECK_NEAR(srgb_to_linear(0.0), 0.0, 0.0);
    CHECK_NEAR(srgb_to_linear(1.0), 1.0, 1e-15);
}

TEST_CASE("image: sRGB bytes are on the curve, clamped and rounded")
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    Image image(3, 1);
    image.at(0, 0) = {-0.5, 0.001, 0.18};
    image.at(1, 0) = {0.5, 1.0, 2.0};
    image.at(2, 0) = {nan, test::infinity, -test::infinity};

    const std::vector<unsigned char> expected{0, 3, 118, 188, 255, 255, 0, 0, 0};
    CHECK(to_srgb8(image) == expected);
}

TEST_CASE("image: pixels without a finite value are counted")
{
    Image image(2, 2);
    CHECK(count_non_finite(image) == 0);

    image.at(0, 0) = {test::infinity, test::infinity, 0.0};  // One pixel, not two.
    image.at(1, 1) = {0.0, std::numeric_limits<double>::quiet_NaN(), 0.0};
    CHECK(count_non_finite(image) == 2);
}

TEST_CASE("files: bytes are kept as they are")
{
    const std::string bytes{"one\r\ntwo\n\0\x1a\xff", 12};
    const std::filesystem::path path = test::output_path("bytes.bin");
    write_file(path, bytes);
    CHECK(read_file(path) == bytes);
    write_file(path, "");
    CHECK(read_file(path).empty());
}

TEST_CASE("files: a file that cannot be opened is an error")
{
    const std::filesystem::path missing = test::output_path("no-such-folder") / "file.bin";
    CHECK_THROWS_AS(read_file(missing), std::runtime_error);
    try {
        write_file(missing, "bytes");
        CHECK(false);
    } catch (const std::runtime_error& error) {
        CHECK(std::string_view{error.what()}.starts_with("could not open "));
    }
}

TEST_CASE("files: the extension starts at the last dot and is lower case")
{
    CHECK(lowercase_extension("a/b.c/Render.final.PNG") == ".png");
    CHECK(lowercase_extension("a/b.c/render").empty());
}

TEST_CASE("image file: only the formats that can be written are accepted")
{
    CHECK(is_image_file("a.png"));
    CHECK(is_image_file("a.PpM"));
    CHECK(!is_image_file("a.jpg"));
    CHECK(!is_image_file("png"));
    CHECK_THROWS_AS(write_image(test::output_path("a.jpg"), Image(1, 1)), std::runtime_error);

    // Even if it could be read as one that is.
    test::write_file(test::output_path("a.jpg"), "P6 1 1 255 rgb");
    CHECK_THROWS_AS(read_image(test::output_path("a.jpg")), std::runtime_error);
}

TEST_CASE("image file: the format follows the file name")
{
    const std::filesystem::path png = test::output_path("by-name.Png");
    write_image(png, Image(1, 1));
    CHECK(test::read_file(png).substr(1, 3) == "PNG");
    CHECK(read_image(png).width() == 1);

    const std::filesystem::path ppm = test::output_path("by-name.ppm");
    write_image(ppm, Image(1, 1));
    CHECK(test::read_file(ppm).starts_with("P6"));
    CHECK(read_image(ppm).width() == 1);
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
    CHECK(is_rejected(read_ppm, "empty.ppm", ""));
    CHECK(is_rejected(read_ppm, "text.ppm", "P3\n1 1\n255\n0 0 0\n"));
    CHECK(is_rejected(read_ppm, "no-size.ppm", "P6\nwide 2\n255\nabcdef"));
    CHECK(is_rejected(read_ppm, "zero-width.ppm", "P6\n0 1\n255\n"));
    CHECK(is_rejected(read_ppm, "deep.ppm", "P6\n1 1\n65535\nabcdef"));
    CHECK(is_rejected(read_ppm, "short.ppm", "P6\n2 2\n255\nabc"));
    CHECK(is_rejected(read_ppm, "no-pixels.ppm", "P6\n1 1\n255"));
}

TEST_CASE("ppm: a file that cannot be opened is an error")
{
    const std::filesystem::path missing = test::output_path("no-such-folder") / "image.ppm";
    CHECK_THROWS_AS(read_ppm(missing), std::runtime_error);
    CHECK_THROWS_AS(write_ppm(missing, Image(1, 1)), std::runtime_error);
    CHECK(!std::filesystem::exists(missing));
}

TEST_CASE("png: a written image reads back the same")
{
    // Every byte value in every channel, in a different order in each.
    Image image(32, 8);
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const int i = y * image.width() + x;
            const auto linear = [](int byte) { return srgb_to_linear((byte % 256) / 255.0); };
            image.at(x, y) = {linear(i), linear(255 - i), linear(i + 100)};
        }
    }

    const std::filesystem::path path = test::output_path("round-trip.png");
    write_png(path, image);
    const Image loaded = read_png(path);
    REQUIRE(loaded.width() == 32);
    REQUIRE(loaded.height() == 8);
    CHECK(to_srgb8(loaded) == to_srgb8(image));
    CHECK_NEAR(loaded.at(0, 0).b, image.at(0, 0).b, 1e-15);
}

TEST_CASE("png: a written file says what is in it")
{
    const std::filesystem::path path = test::output_path("header.png");
    write_png(path, Image(300, 2));
    const std::string bytes = test::read_file(path);
    CHECK(bytes.starts_with("\x89PNG\r\n\x1a\n"));

    // The first chunk: 300 x 2 pixels, 8 bits per channel, red green and blue.
    const std::string header{"\0\0\0\x0dIHDR\0\0\x01\x2c\0\0\0\x02\x08\x02", 18};
    REQUIRE(bytes.size() > 26);
    CHECK(bytes.substr(8, 18) == header);
    CHECK(bytes.find("sRGB") != std::string::npos);
}

TEST_CASE("png: a file from another program is read as linear light")
{
    const std::filesystem::path path = test::output_path("by-hand.png");
    test::write_file(path, small_png());
    const Image image = read_png(path);
    REQUIRE(image.width() == 2);
    REQUIRE(image.height() == 2);
    CHECK_COLOR(image.at(0, 0), 1, 0, 0);
    CHECK_COLOR(image.at(1, 0), 0, srgb_to_linear(128 / 255.0), 0);
    CHECK_COLOR(image.at(0, 1), 0, 0, 0);
    CHECK_COLOR(image.at(1, 1), 1, 1, 1);
}

TEST_CASE("png: a file can hold values that are not on the sRGB curve")
{
    const std::filesystem::path path = test::output_path("linear.png");
    test::write_file(path, small_png());
    CHECK_COLOR(read_png(path, Encoding::linear).at(1, 0), 0, 128 / 255.0, 0);
    CHECK_COLOR(read_image(path, Encoding::linear).at(1, 0), 0, 128 / 255.0, 0);
    CHECK_COLOR(read_image(path).at(1, 0), 0, srgb_to_linear(128 / 255.0), 0);

    test::write_file(path, deep_png());
    CHECK_COLOR(read_png(path, Encoding::linear).at(0, 0), 128 / 255.0, 51 / 255.0, 1);
}

TEST_CASE("png: files that are not whole PNG files are rejected")
{
    const std::string whole = small_png();
    CHECK(!is_rejected(read_png_colors, "whole.png", whole));

    CHECK(is_rejected(read_png_colors, "empty.png", ""));
    CHECK(is_rejected(read_png_colors, "text.png", "not an image"));
    CHECK(is_rejected(read_png_colors, "signature-only.png", whole.substr(0, 8)));
    CHECK(is_rejected(read_png_colors, "short.png", whole.substr(0, 60)));

    std::string damaged = whole;
    damaged[50] ^= 1;  // In the pixel data, so its checksum is wrong.
    CHECK(is_rejected(read_png_colors, "damaged.png", damaged));
}

TEST_CASE("png: a file that cannot be opened is an error")
{
    const std::filesystem::path missing = test::output_path("no-such-folder") / "image.png";
    CHECK_THROWS_AS(read_png(missing), std::runtime_error);
    CHECK_THROWS_AS(write_png(missing, Image(1, 1)), std::runtime_error);
    CHECK(!std::filesystem::exists(missing));
}
