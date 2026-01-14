#include "geometry/cylinder.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace lt {
namespace {

constexpr double infinity = std::numeric_limits<double>::infinity();

// The values of t for which a ray is inside something.
struct Span {
    double enter;
    double leave;
};

// Inside the round wall, as if it went on forever: x^2 + z^2 <= 1.
std::optional<Span> span_inside_wall(const Ray& ray)
{
    const double a = ray.direction.x * ray.direction.x + ray.direction.z * ray.direction.z;
    const double half_b = ray.origin.x * ray.direction.x + ray.origin.z * ray.direction.z;
    const double c = ray.origin.x * ray.origin.x + ray.origin.z * ray.origin.z - 1.0;

    // A ray along the axis never crosses the wall.
    if (a == 0.0) {
        return c <= 0.0 ? std::optional{Span{-infinity, infinity}} : std::nullopt;
    }

    const double discriminant = half_b * half_b - a * c;
    if (discriminant < 0.0) {
        return std::nullopt;
    }

    const double root = std::sqrt(discriminant);
    return Span{(-half_b - root) / a, (-half_b + root) / a};
}

// Between the planes of the two caps: -1 <= y <= 1.
std::optional<Span> span_between_caps(const Ray& ray)
{
    // A ray along the planes never crosses them.
    if (ray.direction.y == 0.0) {
        return std::abs(ray.origin.y) <= 1.0 ? std::optional{Span{-infinity, infinity}}
                                             : std::nullopt;
    }

    const double bottom = (-1.0 - ray.origin.y) / ray.direction.y;
    const double top = (1.0 - ray.origin.y) / ray.direction.y;
    return Span{std::min(bottom, top), std::max(bottom, top)};
}

}  // namespace

Cylinder::Cylinder(const Transform& object_to_world)
    : Shape(object_to_world)
{
}

std::optional<Shape::LocalHit> Cylinder::intersect_local(const Ray& ray, double t_min,
                                                         double t_max) const
{
    // The ray is inside the cylinder while it is both inside the wall and
    // between the caps. Wall and caps share this one test, so no ray can slip
    // through the rim where they meet.
    const std::optional<Span> wall = span_inside_wall(ray);
    const std::optional<Span> caps = span_between_caps(ray);
    if (!wall || !caps) {
        return std::nullopt;
    }

    const double enter = std::max(wall->enter, caps->enter);
    const double leave = std::min(wall->leave, caps->leave);
    if (enter > leave) {
        return std::nullopt;
    }

    const auto wall_normal = [&](double t) { return Vec3{ray.at(t).x, 0.0, ray.at(t).z}; };
    const Vec3 leaving_cap_normal{0.0, ray.direction.y > 0.0 ? 1.0 : -1.0, 0.0};

    // A hit on the rim belongs to the wall.
    if (enter > t_min && enter < t_max) {
        const bool through_wall = wall->enter >= caps->enter;
        return LocalHit{.t = enter,
                        .normal = through_wall ? wall_normal(enter) : -leaving_cap_normal};
    }
    if (leave > t_min && leave < t_max) {
        const bool through_wall = wall->leave <= caps->leave;
        return LocalHit{.t = leave,
                        .normal = through_wall ? wall_normal(leave) : leaving_cap_normal};
    }

    return std::nullopt;
}

}  // namespace lt
