#pragma once

#include "core/image.h"

#include <filesystem>

namespace lt {

// What the bytes of a file stand for.
enum class ColorEncoding {
    srgb,    // Colours on the sRGB curve.
    linear,  // Values as they are. A byte of 51 is 0.2.
};

// Both throw std::runtime_error when the file cannot be used.

// Writes 8 bits per channel on the sRGB curve.
void write_png(const std::filesystem::path& path, const Image& image);

// Reads any kind of PNG file. Transparent parts are blended with black.
Image read_png(const std::filesystem::path& path, ColorEncoding encoding = ColorEncoding::srgb);

}  // namespace lt
