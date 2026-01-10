#include "io/ppm.h"

#include <charconv>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>

namespace lt {
namespace {

constexpr int max_side = 65536;

bool is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

// Reads the whitespace-separated header fields. A '#' starts a comment that
// runs to the end of the line.
class HeaderReader {
public:
    explicit HeaderReader(std::string_view data) : data_(data) {}

    std::string_view next_field()
    {
        while (position_ < data_.size()) {
            if (data_[position_] == '#') {
                while (position_ < data_.size() && data_[position_] != '\n') {
                    ++position_;
                }
            } else if (is_space(data_[position_])) {
                ++position_;
            } else {
                break;
            }
        }

        const std::size_t start = position_;
        while (position_ < data_.size() && !is_space(data_[position_])) {
            ++position_;
        }
        return data_.substr(start, position_ - start);
    }

    int next_number()
    {
        const std::string_view field = next_field();
        int value = 0;
        const char* const end = field.data() + field.size();
        const auto [parsed_end, error] = std::from_chars(field.data(), end, value);
        if (field.empty() || error != std::errc{} || parsed_end != end) {
            throw std::runtime_error("expected a number in the header");
        }
        return value;
    }

    // Pixel data starts after the single whitespace byte that ends the header.
    std::string_view pixel_data() const
    {
        if (position_ >= data_.size() || !is_space(data_[position_])) {
            throw std::runtime_error("header is not followed by pixel data");
        }
        return data_.substr(position_ + 1);
    }

private:
    std::string_view data_;
    std::size_t position_ = 0;
};

Image parse_ppm(std::string_view data)
{
    HeaderReader header(data);
    if (header.next_field() != "P6") {
        throw std::runtime_error("not a binary PPM (P6) file");
    }

    const int width = header.next_number();
    const int height = header.next_number();
    const int max_value = header.next_number();
    if (width < 1 || height < 1 || width > max_side || height > max_side) {
        throw std::runtime_error("unsupported image size");
    }
    if (max_value != 255) {
        throw std::runtime_error("only 8-bit channels are supported");
    }

    const std::string_view pixels = header.pixel_data();
    const std::size_t pixel_count =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    if (pixels.size() < pixel_count * 3) {
        throw std::runtime_error("pixel data is shorter than the header says");
    }

    Image image(width, height);
    std::size_t offset = 0;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const auto channel = [&](std::size_t index) {
                return static_cast<unsigned char>(pixels[offset + index]) / 255.0;
            };
            image.at(x, y) = {channel(0), channel(1), channel(2)};
            offset += 3;
        }
    }
    return image;
}

}  // namespace

void write_ppm(const std::filesystem::path& path, const Image& image)
{
    std::ofstream output(path, std::ios::binary);
    if (!output) {
        throw std::runtime_error("could not open " + path.string() + " for writing");
    }

    const std::vector<unsigned char> bytes = to_rgb8(image);
    output << "P6\n" << image.width() << ' ' << image.height() << "\n255\n";
    output.write(reinterpret_cast<const char*>(bytes.data()),
                 static_cast<std::streamsize>(bytes.size()));
    output.close();

    if (!output) {
        throw std::runtime_error("could not write " + path.string());
    }
}

Image read_ppm(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("could not open " + path.string() + " for reading");
    }

    const std::string data{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    try {
        return parse_ppm(data);
    } catch (const std::runtime_error& error) {
        throw std::runtime_error(path.string() + ": " + error.what());
    }
}

}  // namespace lt
