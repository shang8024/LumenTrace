#include "camera.h"

#include <cmath>
#include <numbers>

Camera::Camera(Vec3 position, Vec3 forward, Vec3 up, double vertical_fov_degrees)
    : position_(position), forward_(normalized(forward))
{
    // Set up a square image plane one unit in front of the camera.
    const Vec3 right = normalized(cross(up, forward_));
    const double half_fov = vertical_fov_degrees * std::numbers::pi / 360.0;
    const double half_height = std::tan(half_fov);
    image_right_ = right * half_height;
    image_up_ = cross(forward_, right) * half_height;
}

Ray Camera::ray_at(double x, double y) const
{
    return {position_, forward_ + image_right_ * x + image_up_ * y};
}
