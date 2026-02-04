#pragma once

#include "core/vec.h"

#include <algorithm>

namespace lt {

// A box whose sides lie along the axes. It holds the points from low to high. A new one
// is empty.
struct Box {
    Vec3 low{infinity, infinity, infinity};
    Vec3 high{-infinity, -infinity, -infinity};

    // Grow just enough to hold another box too.
    void add(const Box& other)
    {
        low = {std::min(low.x, other.low.x), std::min(low.y, other.low.y),
               std::min(low.z, other.low.z)};
        high = {std::max(high.x, other.high.x), std::max(high.y, other.high.y),
                std::max(high.z, other.high.z)};
    }

    // Of a box that is not empty.
    Vec3 center() const { return 0.5 * (low + high); }

    // Of the six sides together. 0 for an empty box.
    double surface_area() const
    {
        const Vec3 size = high - low;
        return size.x < 0.0 ? 0.0
                            : 2.0 * (size.x * size.y + size.y * size.z + size.z * size.x);
    }
};

}  // namespace lt
