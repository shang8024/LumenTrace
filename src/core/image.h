#pragma once

#include "core/vec.h"

#include <cstddef>
#include <vector>

namespace lt {

// A grid of linear RGB values. Row 0 is the top of the picture.
class Image {
public:
    // Both sides must be at least 1.
    Image(int width, int height);

    int width() const { return width_; }
    int height() const { return height_; }

    Color& at(int x, int y);
    const Color& at(int x, int y) const;

private:
    std::size_t index(int x, int y) const;

    int width_;
    int height_;
    std::vector<Color> pixels_;
};

// Three bytes per pixel in row order, on the sRGB curve that screens and image files
// use. Each channel is clamped to [0, 1] and scaled to 0..255. A NaN or infinite
// channel becomes 0.
std::vector<unsigned char> to_srgb8(const Image& image);

// The number of pixels that have a NaN or infinite channel.
std::size_t count_non_finite(const Image& image);

// The sRGB curve and its inverse, both from [0, 1] to [0, 1]. Files store values on it
// because equal steps along it look about equally far apart.
double linear_to_srgb(double linear);
double srgb_to_linear(double encoded);

}  // namespace lt
