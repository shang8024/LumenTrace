#pragma once

#include "math/ray.h"
#include "math/vec3.h"
#include "sampling/disc.h"

namespace lt {

// Shows things at one distance sharp, and blurs those that are closer or farther.
struct Lens {
    double radius = 0.0;          // 0 keeps everything sharp, as a pinhole does.
    double focus_distance = 1.0;  // From the camera to the plane that is sharp.
};

// A camera in a right-handed world: with +y up and the view along -z, +x is on
// the right of the image.
class Camera {
public:
    // At the origin, looking along -z with +y up and a 90 degree field of view.
    Camera();

    // Forward and up need not be unit length or perpendicular, but they must
    // not be parallel. The field of view is the full vertical angle.
    Camera(Vec3 position, Vec3 forward, Vec3 up, double vertical_fov_degrees, Lens lens = {});

    // Whether it makes a difference where a ray goes through the lens.
    bool has_lens() const { return has_lens_; }

    // x and y run from -1 to 1 across the image, +x to the right and +y up.
    // aspect is the image width divided by its height. The ray starts at a point of
    // the lens, which is given as if the lens had radius 1.
    Ray ray_at(double x, double y, double aspect = 1.0, DiscPoint lens_point = {}) const;

private:
    Vec3 position_;
    Vec3 forward_;
    Vec3 image_right_;
    Vec3 image_up_;
    Vec3 lens_right_;
    Vec3 lens_up_;
    double focus_distance_;
    bool has_lens_;
};

}  // namespace lt
