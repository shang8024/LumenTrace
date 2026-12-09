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

// Packed sRGB bytes in row order. Clamp to [0, 1] before quantizing; non-finite values become 0.
std::vector<unsigned char> to_srgb8(const Image& image);

std::size_t count_non_finite(const Image& image);

// sRGB transfer functions for values in [0, 1].
double linear_to_srgb(double linear);
double srgb_to_linear(double encoded);

}  // namespace lt
