#include "scene/camera.h"

#include <cmath>
#include <numbers>
#include <stdexcept>

namespace lt {

Camera::Camera()
    : Camera({0.0, 0.0, 0.0}, {0.0, 0.0, -1.0}, {0.0, 1.0, 0.0}, 90.0)
{
}

Camera::Camera(Vec3 position, Vec3 forward, Vec3 up, double vertical_fov_degrees)
    : position_(position)
{
    if (!(vertical_fov_degrees > 0.0 && vertical_fov_degrees < 180.0)) {
        throw std::invalid_argument("Camera field of view must be between 0 and 180 degrees");
    }

    // The cross product has length |forward| |up| sin(angle), so it is zero
    // when either vector is zero or the two are parallel.
    const Vec3 side = cross(forward, up);
    const bool finite = is_finite(position) && is_finite(forward) && is_finite(up);
    if (!finite || !(length(side) > 1e-9 * length(forward) * length(up))) {
        throw std::invalid_argument(
            "Camera position, forward and up must be finite, and forward and up must not be "
            "parallel");
    }

    // Set up an image plane one unit in front of the camera.
    forward_ = normalized(forward);
    const Vec3 right = normalized(cross(forward_, up));
    const double half_fov = vertical_fov_degrees * std::numbers::pi / 360.0;
    const double half_height = std::tan(half_fov);
    image_right_ = right * half_height;
    image_up_ = cross(right, forward_) * half_height;
}

Ray Camera::ray_at(double x, double y, double aspect) const
{
    return {position_, normalized(forward_ + image_right_ * (x * aspect) + image_up_ * y)};
}

}  // namespace lt
