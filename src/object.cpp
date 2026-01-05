#include "object.h"

#include <cmath>

Sphere::Sphere(Vec3 center, double radius)
    : center_(center), radius_(radius)
{
}

std::optional<Hit> Sphere::intersect(const Ray& ray, double t_min, double t_max) const
{
    // Substitute the ray equation into the sphere equation.
    const Vec3 center_to_origin = ray.origin - center_;
    const double a = dot(ray.direction, ray.direction);
    const double half_b = dot(center_to_origin, ray.direction);
    const double c = dot(center_to_origin, center_to_origin) - radius_ * radius_;
    const double discriminant = half_b * half_b - a * c;

    if (a == 0.0 || discriminant < 0.0) {
        return std::nullopt;
    }

    // Check the nearer root first. A ray starting inside uses the exit root.
    const double root = std::sqrt(discriminant);
    const double near_t = (-half_b - root) / a;
    if (near_t > t_min && near_t < t_max) {
        return Hit{near_t};
    }

    const double far_t = (-half_b + root) / a;
    if (far_t > t_min && far_t < t_max) {
        return Hit{far_t};
    }

    return std::nullopt;
}
