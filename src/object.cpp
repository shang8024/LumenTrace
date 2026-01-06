#include "object.h"

#include <cmath>

Object3D::Object3D(const AffineTransform& transform, Material material)
    : transform_(transform), material_(material)
{
}

Ray Object3D::local_ray(const Ray& ray) const
{
    return transform_.to_local(ray);
}

Sphere::Sphere(Vec3 center, double radius, Material material)
    : Sphere(AffineTransform({radius, 0, 0}, {0, radius, 0}, {0, 0, radius}, center), material)
{
}

Sphere::Sphere(const AffineTransform& transform, Material material)
    : Object3D(transform, material)
{
}

std::optional<Hit> Sphere::intersect(const Ray& ray, double t_min, double t_max) const
{
    // Intersect the ray in object space, where the sphere has unit radius.
    const Ray local = local_ray(ray);
    const double a = dot(local.direction, local.direction);
    const double half_b = dot(local.origin, local.direction);
    const double c = dot(local.origin, local.origin) - 1.0;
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

Plane::Plane(const AffineTransform& transform, Material material)
    : Object3D(transform, material)
{
}

std::optional<Hit> Plane::intersect(const Ray& ray, double t_min, double t_max) const
{
    // The local square sits at z = 0 and spans [-1, 1] on x and y.
    const Ray local = local_ray(ray);
    if (local.direction.z == 0.0) {
        return std::nullopt;
    }

    const double t = -local.origin.z / local.direction.z;
    if (!(t > t_min && t < t_max)) {
        return std::nullopt;
    }

    const Vec3 point = local.origin + local.direction * t;
    if (std::abs(point.x) > 1.0 || std::abs(point.y) > 1.0) {
        return std::nullopt;
    }

    return Hit{t};
}
