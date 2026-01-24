#include "geometry/shape.h"

namespace lt {

void Hit::set_shading_normal(Vec3 unit_normal, const Ray& ray)
{
    shading_normal = turned_to_side(unit_normal, front_face ? -ray.direction : ray.direction);
}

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
    Hit hit{
        .t = local_hit->t,
        .point = ray.at(local_hit->t),
        .normal = normal,
        .front_face = dot(ray.direction, normal) < 0.0,
        .uv = local_hit->uv,
        .along_u = object_to_world_.vector_to_world(local_hit->along_u),
        .along_v = object_to_world_.vector_to_world(local_hit->along_v),
        .shading_normal = normal,
    };
    if (const std::optional<Vec3> local_normal = local_hit->shading_normal) {
        hit.set_shading_normal(normalized(object_to_world_.normal_to_world(*local_normal)), ray);
    }
    return hit;
}

}  // namespace lt
