#pragma once

#include "math/ray.h"
#include "math/vec3.h"

namespace lt {

// A pinhole camera in a right-handed world: with +y up and the view along
// -z, +x is on the right of the image.
class Camera {
public:
    // At the origin, looking along -z with +y up and a 90 degree field of view.
    Camera();

    // Forward and up need not be unit length or perpendicular, but they must
    // not be parallel. The field of view is the full vertical angle.
    Camera(Vec3 position, Vec3 forward, Vec3 up, double vertical_fov_degrees);

    // x and y run from -1 to 1 across the image, +x to the right and +y up.
    // aspect is the image width divided by its height.
    Ray ray_at(double x, double y, double aspect = 1.0) const;

private:
    Vec3 position_;
    Vec3 forward_;
    Vec3 image_right_;
    Vec3 image_up_;
};

}  // namespace lt
