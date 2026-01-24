#include "io/image_file.h"

#include "io/files.h"
#include "io/ppm.h"

#include <stdexcept>
#include <string>

namespace lt {
namespace {

[[noreturn]] void fail_unsupported(const std::filesystem::path& path)
{
    throw std::runtime_error(path.string() + ": unsupported image format");
}

}  // namespace

bool is_image_file(const std::filesystem::path& path)
{
    const std::string extension = lowercase_extension(path);
    return extension == ".png" || extension == ".ppm";
}

void write_image(const std::filesystem::path& path, const Image& image)
{
    const std::string extension = lowercase_extension(path);
    if (extension == ".png") {
        write_png(path, image);
    } else if (extension == ".ppm") {
        write_ppm(path, image);
    } else {
        fail_unsupported(path);
    }
}

Image read_image(const std::filesystem::path& path, Encoding encoding)
{
    const std::string extension = lowercase_extension(path);
    if (extension == ".png") {
        return read_png(path, encoding);
    }
    if (extension == ".ppm") {
        return read_ppm(path);
    }
    fail_unsupported(path);
}

}  // namespace lt
