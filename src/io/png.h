#pragma once

#include "image/image.h"

#include <filesystem>

namespace lt {

// What the bytes of a file stand for.
enum class Encoding {
    srgb,    // Colours on the sRGB curve.
    linear,  // Values as they are. A byte of 51 is 0.2.
};

// PNG files with 8 bits per channel on the sRGB curve. Both functions throw
// std::runtime_error when the file cannot be used.
void write_png(const std::filesystem::path& path, const Image& image);

// Reads any kind of PNG file. Transparent parts are blended with black.
Image read_png(const std::filesystem::path& path, Encoding encoding = Encoding::srgb);

}  // namespace lt
