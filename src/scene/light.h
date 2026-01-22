#pragma once

#include "math/color.h"
#include "math/transform.h"
#include "math/vec3.h"
#include "scene/texture.h"

#include <memory>

namespace lt {

// Light from a single point, the same in every direction. It does not fade
// with distance.
struct PointLight {
    Vec3 position;
    Color intensity{1.0, 1.0, 1.0};
};

// Light from the front of a parallelogram, which has the place and the shape of
// a Quad with the same transform. The parallelogram itself cannot be seen.
struct AreaLight {
    Transform placement;

    // Of all of it. A place that can see half of it gets half as much.
    Color intensity{1.0, 1.0, 1.0};

    // Filters the light, if there is one, as the picture that covers the front.
    std::shared_ptr<const Texture> texture{};

    // A square number. The front is cut into that many cells, and each place is
    // lit from a random point of each. With 1, it is lit from the centre.
    int samples = 16;
};

}  // namespace lt
