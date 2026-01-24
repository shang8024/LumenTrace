#include "geometry/quad.h"

#include <cmath>

namespace lt {

Quad::Quad(const Transform& object_to_world)
    : Shape(object_to_world)
{
}

std::optional<Shape::LocalHit> Quad::intersect_local(const Ray& ray, double t_min,
                                                     double t_max) const
{
    // A ray parallel to the plane never crosses it.
    if (ray.direction.z == 0.0) {
        return std::nullopt;
    }

    const double t = -ray.origin.z / ray.direction.z;
    if (!(t > t_min && t < t_max)) {
        return std::nullopt;
    }

    // The edges belong to the square.
    const Vec3 point = ray.at(t);
    if (std::abs(point.x) > 1.0 || std::abs(point.y) > 1.0) {
        return std::nullopt;
    }

    return LocalHit{.t = t,
                    .normal = {0.0, 0.0, 1.0},
                    .uv = {0.5 * (point.x + 1.0), 0.5 * (point.y + 1.0)},
                    .along_u = {1.0, 0.0, 0.0},
                    .along_v = {0.0, 1.0, 0.0}};
}

}  // namespace lt
