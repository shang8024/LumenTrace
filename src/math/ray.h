#pragma once

#include "math/vec3.h"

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

}  // namespace lt
