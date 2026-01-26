#pragma once

#include "core/ray.h"
#include "core/vec.h"

#include <array>

namespace lt {

// An invertible affine map from object space to world space.
class Transform {
public:
    // The identity map.
    Transform() = default;

    // The axes are the world-space images of the object-space unit axes.
    static Transform from_axes(Vec3 x_axis, Vec3 y_axis, Vec3 z_axis, Vec3 translation = {});
    static Transform translate(Vec3 offset);
    static Transform scale(Vec3 factors);
    static Transform scale(double factor);

    // Rotations are counter-clockwise when the axis points at the viewer.
    static Transform rotate_x(double degrees);
    static Transform rotate_y(double degrees);
    static Transform rotate_z(double degrees);

    Vec3 point_to_world(Vec3 point) const;
    Vec3 point_to_local(Vec3 point) const;

    // The way from one point to another. Translation leaves it as it is.
    Vec3 vector_to_world(Vec3 vector) const;

    // By the inverse transpose, so a normal stays perpendicular to its surface under
    // non-uniform scale and shear. The result is not unit length.
    Vec3 normal_to_world(Vec3 normal) const;

    // The other way: the normal in object space of a surface whose normal in world space
    // is given. Not unit length either.
    Vec3 normal_to_local(Vec3 normal) const;

    // The direction is not renormalized, so t names the same point in both spaces.
    Ray ray_to_local(const Ray& ray) const;

    // outer * inner maps a point through inner first, then through outer.
    friend Transform operator*(const Transform& outer, const Transform& inner);

private:
    using Matrix = std::array<Vec3, 3>;  // The rows of a 3x3 matrix.

    // Throws std::invalid_argument unless the map is finite and invertible.
    Transform(const Matrix& linear, Vec3 translation);

    Matrix linear_{Vec3{1.0, 0.0, 0.0}, Vec3{0.0, 1.0, 0.0}, Vec3{0.0, 0.0, 1.0}};
    Matrix inverse_{Vec3{1.0, 0.0, 0.0}, Vec3{0.0, 1.0, 0.0}, Vec3{0.0, 0.0, 1.0}};
    Vec3 translation_{};
};

}  // namespace lt
