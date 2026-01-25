#include "io/image_file.h"

#include "io/files.h"

#include <png.h>

#include <array>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace lt {
namespace {

constexpr png_uint_32 max_png_side = 16384;

// The simplified interface of libpng. Its functions return 0 on an error and
// leave a message here, so no error jumps past a destructor.
struct Png : png_image {
    Png() : png_image{} { version = PNG_IMAGE_VERSION; }
    ~Png() { png_image_free(this); }
    Png(const Png&) = delete;
    Png& operator=(const Png&) = delete;

    [[noreturn]] void fail(const std::filesystem::path& path) const
    {
        throw std::runtime_error(path.string() + ": " + message);
    }
};

// The value that each byte stands for.
std::array<double, 256> make_values(ColorEncoding encoding)
{
    std::array<double, 256> values{};
    for (std::size_t i = 0; i < values.size(); ++i) {
        const double share = static_cast<double>(i) / 255.0;
        values[i] = encoding == ColorEncoding::srgb ? srgb_to_linear(share) : share;
    }
    return values;
}

}  // namespace

void write_png(const std::filesystem::path& path, const Image& image)
{
    Png png;
    png.width = static_cast<png_uint_32>(image.width());
    png.height = static_cast<png_uint_32>(image.height());
    png.format = PNG_FORMAT_RGB;

    const std::vector<unsigned char> pixels = to_srgb8(image);
    std::vector<char> file(PNG_IMAGE_PNG_SIZE_MAX(png));
    png_alloc_size_t size = file.size();
    if (!png_image_write_to_memory(&png, file.data(), &size, 0, pixels.data(), 0, nullptr)) {
        png.fail(path);
    }
    write_file(path, std::string_view{file.data(), size});
}

Image read_png(const std::filesystem::path& path, ColorEncoding encoding)
{
    const std::string file = read_file(path);

    Png png;
    if (!png_image_begin_read_from_memory(&png, file.data(), file.size())) {
        png.fail(path);
    }
    if (png.width > max_png_side || png.height > max_png_side) {
        throw std::runtime_error(path.string() + ": unsupported image size");
    }

    // Otherwise libpng puts the values of files with 16 bits per channel on the curve.
    if (encoding == ColorEncoding::linear) {
        png.flags |= PNG_IMAGE_FLAG_16BIT_sRGB;
    }

    png.format = PNG_FORMAT_RGB;
    std::vector<unsigned char> pixels(std::size_t{png.width} * png.height * 3);
    const png_color black{0, 0, 0};
    if (!png_image_finish_read(&png, &black, pixels.data(), 0, nullptr)) {
        png.fail(path);
    }

    const std::array<double, 256> values = make_values(encoding);
    Image image(static_cast<int>(png.width), static_cast<int>(png.height));
    std::size_t offset = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            image.at(x, y) = {values[pixels[offset]], values[pixels[offset + 1]],
                              values[pixels[offset + 2]]};
            offset += 3;
        }
    }
    return image;
}

}  // namespace lt
