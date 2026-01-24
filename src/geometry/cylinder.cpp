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

    const auto wall_hit = [&](double t) {
        const Vec3 point = ray.at(t);
        return LocalHit{.t = t,
                        .normal = {point.x, 0.0, point.z},
                        .uv = {u_around_y_axis(point.x, point.z), 0.5 * (point.y + 1.0)},
                        .along_u = {point.z, 0.0, -point.x},
                        .along_v = {0.0, 1.0, 0.0}};
    };

    // The cap is at y = 1 or at y = -1.
    const auto cap_hit = [&](double t, double y) {
        const Vec3 point = ray.at(t);
        return LocalHit{.t = t,
                        .normal = {0.0, y, 0.0},
                        .uv = {0.5 * (point.x + 1.0), 0.5 * (1.0 - y * point.z)},
                        .along_u = {1.0, 0.0, 0.0},
                        .along_v = {0.0, 0.0, -y}};
    };

    // A hit on the rim belongs to the wall.
    const double far_cap = ray.direction.y > 0.0 ? 1.0 : -1.0;
    if (enter > t_min && enter < t_max) {
        return wall->enter >= caps->enter ? wall_hit(enter) : cap_hit(enter, -far_cap);
    }
    if (leave > t_min && leave < t_max) {
        return wall->leave <= caps->leave ? wall_hit(leave) : cap_hit(leave, far_cap);
    }

    return std::nullopt;
}

}  // namespace lt
