#pragma once

#include "core/image.h"
#include "core/vec.h"

namespace lt {

// An image that covers a surface.
class Texture {
public:
    virtual ~Texture() = default;

    // The colour at a place of the surface. See Hit::uv.
    virtual Color sample(Vec2 uv) const = 0;
};

// Squares of two colours in turn. The lower left one has the first colour.
class CheckerTexture final : public Texture {
public:
    // There must be at least one column and one row.
    CheckerTexture(Color first, Color second, int columns, int rows);

    Color sample(Vec2 uv) const override;

private:
    Color first_;
    Color second_;
    int columns_;
    int rows_;
};

// An image that starts in the lower left corner and repeats. Colours between pixel
// centres are blended, across the edges too, so a wrapped image has no seam.
class ImageTexture final : public Texture {
public:
    static constexpr double max_repeat = 10000.0;

    // How many times the image fits into the texture across and up. Both must
    // be above 0 and at most max_repeat.
    explicit ImageTexture(Image image, double repeat_across = 1.0, double repeat_up = 1.0);

    Color sample(Vec2 uv) const override;

private:
    Image image_;
    double repeat_across_;
    double repeat_up_;
};

}  // namespace lt
