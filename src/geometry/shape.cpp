#include "geometry/shape.h"

namespace lt {

Shape::Shape(const Transform& object_to_world)
    : object_to_world_(object_to_world)
{
}

std::optional<Hit> Shape::intersect(const Ray& ray, double t_min, double t_max) const
{
    const Ray local_ray = object_to_world_.ray_to_local(ray);
    const std::optional<LocalHit> local_hit = intersect_local(local_ray, t_min, t_max);
    if (!local_hit) {
        return std::nullopt;
    }

    const Vec3 normal = normalized(object_to_world_.normal_to_world(local_hit->normal));
    return Hit{
        .t = local_hit->t,
        .point = ray.at(local_hit->t),
        .normal = normal,
        .front_face = dot(ray.direction, normal) < 0.0,
        .uv = local_hit->uv,
    };
}

}  // namespace lt
