#pragma once

#include "image/image.h"

#include <filesystem>

namespace lt {

// Whether the end of the file name is one that write_image knows: .png or
// .ppm, in any letter case.
bool is_image_file(const std::filesystem::path& path);

// Write the kind of file that the file name asks for. PNG files are on the
// sRGB curve, as viewers expect. PPM files are linear. Throws
// std::runtime_error when the file cannot be written or is of another kind.
void write_image(const std::filesystem::path& path, const Image& image);

}  // namespace lt
