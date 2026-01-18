#pragma once

#include "math/color.h"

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

// Three bytes per pixel in row order. Each channel is clamped to [0, 1] and
// scaled to 0..255 with no tone curve. A NaN or infinite channel becomes 0.
std::vector<unsigned char> to_rgb8(const Image& image);

// The same, with each channel on the sRGB curve that screens and most image
// files use.
std::vector<unsigned char> to_srgb8(const Image& image);

// The number of pixels that have a NaN or infinite channel.
std::size_t count_non_finite(const Image& image);

}  // namespace lt
