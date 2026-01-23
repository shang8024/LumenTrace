#pragma once

#include <cmath>
#include <numbers>

namespace lt {

// A point of the disc of radius 1 around the origin.
struct DiscPoint {
    double x = 0.0;
    double y = 0.0;
};

// Spread the points of the square from 0 to 1 over the disc, by Shirley and Chiu's
// concentric map. Squares around the centre become circles. Places of the same size
// in the square have the same size on the disc, so points stay evenly spread.
inline DiscPoint square_to_disc(double x, double y)
{
    const double a = 2.0 * x - 1.0;
    const double b = 2.0 * y - 1.0;
    if (a == 0.0 && b == 0.0) {
        return {};
    }

    // The larger one is the radius of the circle, and the other says how far along
    // a quarter of it.
    constexpr double eighth = std::numbers::pi / 4.0;
    if (std::abs(a) > std::abs(b)) {
        const double angle = eighth * (b / a);
        return {a * std::cos(angle), a * std::sin(angle)};
    }
    const double angle = eighth * (a / b);
    return {b * std::sin(angle), b * std::cos(angle)};
}

}  // namespace lt
