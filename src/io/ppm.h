#pragma once

#include "render/image.h"

#include <filesystem>

namespace lt {

// Binary PPM (P6) with 8 bits per channel. Both functions throw
// std::runtime_error when the file cannot be used.
void write_ppm(const std::filesystem::path& path, const Image& image);
Image read_ppm(const std::filesystem::path& path);

}  // namespace lt
