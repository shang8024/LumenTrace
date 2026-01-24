#pragma once

#include "image/image.h"
#include "io/png.h"

#include <filesystem>

namespace lt {

// Whether the end of the file name is one that the functions below know: .png
// or .ppm, in any letter case.
bool is_image_file(const std::filesystem::path& path);

// Write the kind of file that the file name asks for. PNG files are on the
// sRGB curve, as viewers expect. PPM files are linear. Throws
// std::runtime_error when the file cannot be written or is of another kind.
void write_image(const std::filesystem::path& path, const Image& image);

// Read a file that the file name says is of one of these kinds. Throws
// std::runtime_error when the file cannot be read. encoding is for PNG files. PPM
// files are always linear.
Image read_image(const std::filesystem::path& path, Encoding encoding = Encoding::srgb);

}  // namespace lt
