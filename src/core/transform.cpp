#include "core/transform.h"

#include <cmath>
#include <numbers>
#include <stdexcept>

namespace lt {
namespace {

using Matrix = std::array<Vec3, 3>;

Vec3 multiply(const Matrix& matrix, Vec3 v)
{
    return {dot(matrix[0], v), dot(matrix[1], v), dot(matrix[2], v)};
}

Matrix transposed(const Matrix& matrix)
{
    return {
        Vec3{matrix[0].x, matrix[1].x, matrix[2].x},
        Vec3{matrix[0].y, matrix[1].y, matrix[2].y},
        Vec3{matrix[0].z, matrix[1].z, matrix[2].z},
    };
}

Matrix multiply(const Matrix& a, const Matrix& b)
{
    const Matrix columns = transposed(b);
    return {
        Vec3{dot(a[0], columns[0]), dot(a[0], columns[1]), dot(a[0], columns[2])},
        Vec3{dot(a[1], columns[0]), dot(a[1], columns[1]), dot(a[1], columns[2])},
        Vec3{dot(a[2], columns[0]), dot(a[2], columns[1]), dot(a[2], columns[2])},
    };
}

double radians(double degrees)
{
    return degrees * std::numbers::pi / 180.0;
}

}  // namespace

Transform::Transform(const Matrix& linear, Vec3 translation)
    : linear_(linear), translation_(translation)
{
    // The columns of the linear part are the images of the three unit axes.
    const Matrix axes = transposed(linear);
    const Vec3 x_row = cross(axes[1], axes[2]);
    const double determinant = dot(axes[0], x_row);

    // Compare the volume the axes span with the volume of a box that has the
    // same edge lengths. The ratio does not depend on the overall scale, and
    // the comparison is false for NaN.
    const double box_volume = length(axes[0]) * length(axes[1]) * length(axes[2]);
    if (!is_finite(translation) || !(std::abs(determinant) > 1e-12 * box_volume)) {
        throw std::invalid_argument("Transform must be finite and invertible");
    }

    const double inverse_determinant = 1.0 / determinant;
    inverse_ = {
        x_row * inverse_determinant,
        cross(axes[2], axes[0]) * inverse_determinant,
        cross(axes[0], axes[1]) * inverse_determinant,
    };
}

Transform Transform::from_axes(Vec3 x_axis, Vec3 y_axis, Vec3 z_axis, Vec3 translation)
{
    return Transform(transposed({x_axis, y_axis, z_axis}), translation);
}

Transform Transform::translate(Vec3 offset)
{
    return Transform(Transform{}.linear_, offset);
}

Transform Transform::scale(Vec3 factors)
{
    return from_axes({factors.x, 0.0, 0.0}, {0.0, factors.y, 0.0}, {0.0, 0.0, factors.z});
}

Transform Transform::scale(double factor)
{
    return scale(Vec3{factor, factor, factor});
}

Transform Transform::rotate_x(double degrees)
{
    const double c = std::cos(radians(degrees));
    const double s = std::sin(radians(degrees));
    return Transform({Vec3{1.0, 0.0, 0.0}, Vec3{0.0, c, -s}, Vec3{0.0, s, c}}, {});
}

Transform Transform::rotate_y(double degrees)
{
    const double c = std::cos(radians(degrees));
    const double s = std::sin(radians(degrees));
    return Transform({Vec3{c, 0.0, s}, Vec3{0.0, 1.0, 0.0}, Vec3{-s, 0.0, c}}, {});
}

Transform Transform::rotate_z(double degrees)
{
    const double c = std::cos(radians(degrees));
    const double s = std::sin(radians(degrees));
    return Transform({Vec3{c, -s, 0.0}, Vec3{s, c, 0.0}, Vec3{0.0, 0.0, 1.0}}, {});
}

Vec3 Transform::point_to_world(Vec3 point) const
{
    return multiply(linear_, point) + translation_;
}

Vec3 Transform::point_to_local(Vec3 point) const
{
    return multiply(inverse_, point - translation_);
}

Vec3 Transform::vector_to_world(Vec3 vector) const
{
    return multiply(linear_, vector);
}

Vec3 Transform::normal_to_world(Vec3 normal) const
{
    // Multiply by the transpose of the inverse: combine its rows as columns.
    return inverse_[0] * normal.x + inverse_[1] * normal.y + inverse_[2] * normal.z;
}

Vec3 Transform::normal_to_local(Vec3 normal) const
{
    // Multiply by the transpose of the linear part.
    return linear_[0] * normal.x + linear_[1] * normal.y + linear_[2] * normal.z;
}

Ray Transform::ray_to_local(const Ray& ray) const
{
    // Translation moves the origin only. A direction has no position.
    return {point_to_local(ray.origin), multiply(inverse_, ray.direction)};
}

Transform operator*(const Transform& outer, const Transform& inner)
{
    return Transform(multiply(outer.linear_, inner.linear_),
                     multiply(outer.linear_, inner.translation_) + outer.translation_);
}

}  // namespace lt
