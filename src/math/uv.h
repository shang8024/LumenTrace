#pragma once

#include <cmath>
#include <numbers>

namespace lt {

// A place on a surface, as a place in the picture that covers it. u runs from 0
// at the picture's left edge to 1 at its right, and v from 0 at the bottom to 1
// at the top.
struct Uv {
    double u = 0.0;
    double v = 0.0;
};

// The u of a picture wrapped around the y axis. Its middle is at +z, and its
// edges meet at -z.
inline double u_around_y_axis(double x, double z)
{
    return 0.5 + std::atan2(x, z) / (2.0 * std::numbers::pi);
}

}  // namespace lt
