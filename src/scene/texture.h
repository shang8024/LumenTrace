#pragma once

#include "image/image.h"
#include "math/color.h"
#include "math/uv.h"

namespace lt {

// A picture that covers a surface.
class Texture {
public:
    virtual ~Texture() = default;

    virtual Color at(Uv uv) const = 0;
};

// Squares of two colours in turn. The one in the lower left corner has the
// first colour.
class Checkerboard final : public Texture {
public:
    // There must be at least one column and one row.
    Checkerboard(Color first, Color second, int columns, int rows);

    Color at(Uv uv) const override;

private:
    Color first_;
    Color second_;
    int columns_;
    int rows_;
};

// An image, with the colours between the centres of its pixels blended. It
// starts in the lower left corner and repeats. Past an edge the blending goes on
// to the opposite one, so that an image wrapped around a shape has no seam.
class ImageTexture final : public Texture {
public:
    // The largest number of times an image repeats.
    static constexpr double max_repeat = 10000.0;

    // How many times the image fits into the picture across and up. Both must
    // be above 0 and at most max_repeat.
    explicit ImageTexture(Image image, double repeat_across = 1.0, double repeat_up = 1.0);

    Color at(Uv uv) const override;

private:
    Image image_;
    double repeat_across_;
    double repeat_up_;
};

}  // namespace lt
