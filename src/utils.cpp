#include "utils.h"

#include <stdexcept>

AffineTransform::AffineTransform(Vec3 x_axis, Vec3 y_axis, Vec3 z_axis, Vec3 translation)
    : translation_(translation)
{
    // The axes are columns of the local-to-world linear map.
    const Vec3 x_row = cross(y_axis, z_axis);
    const double determinant = dot(x_axis, x_row);
    if (determinant == 0.0 || !std::isfinite(determinant)) {
        throw std::invalid_argument("Object transform must be invertible");
    }

    const double inverse_determinant = 1.0 / determinant;
    inverse_x_ = x_row * inverse_determinant;
    inverse_y_ = cross(z_axis, x_axis) * inverse_determinant;
    inverse_z_ = cross(x_axis, y_axis) * inverse_determinant;
}

Vec3 AffineTransform::inverse_linear(Vec3 value) const
{
    return {dot(inverse_x_, value), dot(inverse_y_, value), dot(inverse_z_, value)};
}

Ray AffineTransform::to_local(const Ray& ray) const
{
    // Translation applies to the ray origin. Keep the direction unnormalized so t stays the same.
    return {inverse_linear(ray.origin - translation_), inverse_linear(ray.direction)};
}
