#pragma once

#include "core/vec.h"

#include <algorithm>
#include <cmath>

namespace lt {

// World-space directions are unit length. Object-space directions keep their transformed
// length so t is unchanged.
struct Ray {
    Vec3 origin;
    Vec3 direction;

    constexpr Vec3 at(double t) const { return origin + direction * t; }
};

// The offset scales with position to account for rounding error.
inline double rounding_margin(Vec3 point)
{
    return 1e-9 * std::max({1.0, std::abs(point.x), std::abs(point.y), std::abs(point.z)});
}

// Offset along the normal on the outgoing side to avoid self-intersections.
inline Ray spawn_ray(Vec3 point, Vec3 normal, Vec3 direction)
{
    const double side = dot(direction, normal) < 0.0 ? -1.0 : 1.0;
    return {point + normal * (side * rounding_margin(point)), direction};
}

}  // namespace lt
