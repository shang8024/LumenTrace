#pragma once

#include "math/color.h"
#include "math/vec3.h"

namespace lt {

// Light from a single point, the same in every direction. It does not fade
// with distance.
struct PointLight {
    Vec3 position;
    Color intensity{1.0, 1.0, 1.0};
};

}  // namespace lt
