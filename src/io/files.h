#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace lt {

// Whole files as bytes. Both functions throw std::runtime_error when the file
// cannot be used.
std::string read_file(const std::filesystem::path& path);
void write_file(const std::filesystem::path& path, std::string_view bytes);

// The end of a file name from its last dot on, such as ".png", in lower case.
std::string lowercase_extension(const std::filesystem::path& path);

}  // namespace lt
