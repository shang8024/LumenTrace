#pragma once

#include "math/vec3.h"

#include <algorithm>
#include <cmath>

namespace lt {

// The points origin + direction * t.
//
// World-space rays have a unit-length direction, so t is a distance. Shapes
// intersect an object-space copy whose direction keeps its transformed
// length, which makes one t name the same point in both spaces.
struct Ray {
    Vec3 origin;
    Vec3 direction;

    constexpr Vec3 at(double t) const { return origin + direction * t; }
};

// A ray that leaves a surface at a point. A computed hit point is off the
// surface by a rounding error, and a ray that started there could hit the
// surface it came from. So the origin is moved along the normal, to the side
// the ray goes to, by more than that error. The error grows with the point's
// coordinates, and the step grows with it.
inline Ray spawn_ray(Vec3 point, Vec3 normal, Vec3 direction)
{
    const double size =
        std::max({1.0, std::abs(point.x), std::abs(point.y), std::abs(point.z)});
    const double side = dot(direction, normal) < 0.0 ? -1.0 : 1.0;
    return {point + normal * (side * 1e-9 * size), direction};
}

}  // namespace lt
