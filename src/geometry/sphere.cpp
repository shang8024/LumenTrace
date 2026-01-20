#include "geometry/sphere.h"

#include <cmath>
#include <initializer_list>
#include <numbers>
#include <stdexcept>

namespace lt {
namespace {

Uv uv_at(Vec3 point)
{
    const double from_axis = std::sqrt(point.x * point.x + point.z * point.z);
    return {u_around_y_axis(point.x, point.z),
            0.5 + std::atan2(point.y, from_axis) / std::numbers::pi};
}

Transform placement(Vec3 center, double radius)
{
    if (!(radius > 0.0)) {
        throw std::invalid_argument("Sphere radius must be positive");
    }
    return Transform::translate(center) * Transform::scale(radius);
}

}  // namespace

Sphere::Sphere(Vec3 center, double radius)
    : Sphere(placement(center, radius))
{
}

Sphere::Sphere(const Transform& object_to_world)
    : Shape(object_to_world)
{
}

std::optional<Shape::LocalHit> Sphere::intersect_local(const Ray& ray, double t_min,
                                                       double t_max) const
{
    // Solve |origin + direction * t|^2 = 1 for t.
    const double a = dot(ray.direction, ray.direction);
    const double half_b = dot(ray.origin, ray.direction);
    const double c = dot(ray.origin, ray.origin) - 1.0;
    const double discriminant = half_b * half_b - a * c;

    if (a == 0.0 || discriminant < 0.0) {
        return std::nullopt;
    }

    // Check the nearer root first. A ray that starts inside uses the exit root.
    const double root = std::sqrt(discriminant);
    for (const double t : {(-half_b - root) / a, (-half_b + root) / a}) {
        if (t > t_min && t < t_max) {
            // On a unit sphere the outward normal is the point itself.
            const Vec3 point = ray.at(t);
            return LocalHit{.t = t, .normal = point, .uv = uv_at(point)};
        }
    }

    return std::nullopt;
}

}  // namespace lt
