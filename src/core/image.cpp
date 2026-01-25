#include "core/image.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <initializer_list>
#include <stdexcept>

namespace lt {
namespace {

unsigned char to_byte(double value)
{
    if (!std::isfinite(value)) {
        return 0;
    }
    return static_cast<unsigned char>(std::lround(255.0 * std::clamp(value, 0.0, 1.0)));
}

std::size_t pixel_count(int width, int height)
{
    if (width < 1 || height < 1) {
        throw std::invalid_argument("Image width and height must be at least 1");
    }
    return static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
}

}  // namespace

Image::Image(int width, int height)
    : width_(width), height_(height), pixels_(pixel_count(width, height))
{
}

std::size_t Image::index(int x, int y) const
{
    assert(x >= 0 && x < width_ && y >= 0 && y < height_);
    return static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) +
           static_cast<std::size_t>(x);
}

Color& Image::at(int x, int y)
{
    return pixels_[index(x, y)];
}

const Color& Image::at(int x, int y) const
{
    return pixels_[index(x, y)];
}

std::vector<unsigned char> to_srgb8(const Image& image)
{
    std::vector<unsigned char> bytes;
    bytes.reserve(static_cast<std::size_t>(image.width()) *
                  static_cast<std::size_t>(image.height()) * 3);

    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const Color& color = image.at(x, y);
            for (const double channel : {color.r, color.g, color.b}) {
                bytes.push_back(to_byte(linear_to_srgb(channel)));
            }
        }
    }
    return bytes;
}

std::size_t count_non_finite(const Image& image)
{
    std::size_t count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (!is_finite(image.at(x, y))) {
                ++count;
            }
        }
    }
    return count;
}

// The numbers are those of the standard, IEC 61966-2-1. A straight piece near
// black keeps the slope finite there.

double linear_to_srgb(double linear)
{
    if (linear <= 0.0031308) {
        return 12.92 * linear;
    }
    return 1.055 * std::pow(linear, 1.0 / 2.4) - 0.055;
}

double srgb_to_linear(double encoded)
{
    if (encoded <= 0.04045) {
        return encoded / 12.92;
    }
    return std::pow((encoded + 0.055) / 1.055, 2.4);
}

}  // namespace lt
