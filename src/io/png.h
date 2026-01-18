#pragma once

#include "image/image.h"

#include <filesystem>

namespace lt {

// PNG files with 8 bits per channel on the sRGB curve. Both functions throw
// std::runtime_error when the file cannot be used.
void write_png(const std::filesystem::path& path, const Image& image);

// Reads any kind of PNG file. Transparent parts are blended with black.
Image read_png(const std::filesystem::path& path);

}  // namespace lt
