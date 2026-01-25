#include "scene/camera.h"

#include <cmath>
#include <numbers>
#include <stdexcept>

namespace lt {

Camera::Camera()
    : Camera({0.0, 0.0, 0.0}, {0.0, 0.0, -1.0}, {0.0, 1.0, 0.0}, 90.0)
{
}

Camera::Camera(Vec3 position, Vec3 forward, Vec3 up, double vertical_fov_degrees, Lens lens)
    : position_(position), focus_distance_(lens.focus_distance), has_lens_(lens.radius > 0.0)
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
    if (!(lens.radius >= 0.0 && std::isfinite(lens.radius))) {
        throw std::invalid_argument("Camera lens radius must be finite and not negative");
    }
    if (!(lens.focus_distance > 0.0 && std::isfinite(lens.focus_distance))) {
        throw std::invalid_argument("Camera focus distance must be finite and greater than 0");
    }

    // Set up an image plane one unit in front of the camera.
    forward_ = normalized(forward);
    const Vec3 right = normalized(cross(forward_, up));
    const double half_fov = vertical_fov_degrees * std::numbers::pi / 360.0;
    const double half_height = std::tan(half_fov);
    const Vec3 upward = cross(right, forward_);
    image_right_ = right * half_height;
    image_up_ = upward * half_height;
    lens_right_ = right * lens.radius;
    lens_up_ = upward * lens.radius;
}

Ray Camera::generate_ray(double x, double y, double aspect, Vec2 lens_point) const
{
    // Rays from all over the lens meet in the plane that is sharp.
    const Vec3 from_center = forward_ + image_right_ * (x * aspect) + image_up_ * y;
    const Vec3 offset = lens_right_ * lens_point.x + lens_up_ * lens_point.y;
    return {position_ + offset, normalized(from_center - offset * (1.0 / focus_distance_))};
}

}  // namespace lt
