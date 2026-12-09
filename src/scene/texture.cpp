#include "scene/texture.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <stdexcept>
#include <utility>

namespace lt {
namespace {

// The number of the square that a place from 0 to 1 is in. Both ends belong to a
// square.
double square_at(double place, int squares)
{
    return std::clamp(std::floor(place * squares), 0.0, squares - 1.0);
}

// Two pixels side by side in a row or column that repeats, and how much of the
// second to blend in.
struct TexelPair {
    int first;
    int second;
    double share;
};

// The neighbours whose centres a place lies between. The place is in pixels from
// the start of pixel 0, so the centre of pixel 0 is at 0.5.
TexelPair texel_pair_at(double place, int size)
{
    const double from_center = place - 0.5;
    const double before = std::floor(from_center);
    const double wrapped = std::fmod(before, size);
    const int first = static_cast<int>(wrapped < 0.0 ? wrapped + size : wrapped);
    return {first, (first + 1) % size, from_center - before};
}

Color blend(Color first, Color second, double share)
{
    return first * (1.0 - share) + second * share;
}

}  // namespace

CheckerTexture::CheckerTexture(Color first, Color second, int columns, int rows)
    : first_(first), second_(second), columns_(columns), rows_(rows)
{
    if (columns < 1 || rows < 1) {
        throw std::invalid_argument("A checkerboard must have at least one column and one row");
    }
}

Color CheckerTexture::sample(Vec2 uv) const
{
    const double steps = square_at(uv.x, columns_) + square_at(uv.y, rows_);
    return std::fmod(steps, 2.0) == 0.0 ? first_ : second_;
}

ImageTexture::ImageTexture(Image image, double repeat_across, double repeat_up)
    : image_(std::move(image)), repeat_across_(repeat_across), repeat_up_(repeat_up)
{
    for (const double repeat : {repeat_across, repeat_up}) {
        if (!(repeat > 0.0 && repeat <= max_repeat)) {
            throw std::invalid_argument(
                "A texture must repeat more than 0 and at most 10000 times");
        }
    }
}

Color ImageTexture::sample(Vec2 uv) const
{
    // Rows go down from the top, and uv.y goes up from the bottom.
    const double x = uv.x * repeat_across_ * image_.width();
    const double y = (1.0 - uv.y * repeat_up_) * image_.height();
    const TexelPair column = texel_pair_at(x, image_.width());
    const TexelPair row = texel_pair_at(y, image_.height());

    const auto along_row = [&](int pixel_y) {
        return blend(image_.at(column.first, pixel_y), image_.at(column.second, pixel_y),
                     column.share);
    };
    return blend(along_row(row.first), along_row(row.second), row.share);
}

}  // namespace lt
