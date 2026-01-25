#pragma once

#include "core/vec.h"

#include <algorithm>
#include <cmath>

namespace lt {

// The points origin + direction * t. A world-space ray has a unit direction, so t is a
// distance. Its object-space copy keeps the transformed length, so t names the same
// point in both spaces.
struct Ray {
    Vec3 origin;
    Vec3 direction;

    constexpr Vec3 at(double t) const { return origin + direction * t; }
};

// A ray that leaves a surface. The origin moves along the normal, to the side the ray
// goes to, so that rounding in the hit point cannot make the ray hit the surface it came
// from. The step grows with the point's coordinates, as the rounding error does.
inline Ray spawn_ray(Vec3 point, Vec3 normal, Vec3 direction)
{
    const double size =
        std::max({1.0, std::abs(point.x), std::abs(point.y), std::abs(point.z)});
    const double side = dot(direction, normal) < 0.0 ? -1.0 : 1.0;
    return {point + normal * (side * 1e-9 * size), direction};
}

}  // namespace lt
