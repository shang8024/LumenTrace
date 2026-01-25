#include "scene/scene.h"

#include <algorithm>
#include <utility>

namespace lt {

void Material::apply_normal_map(Hit& hit) const
{
    if (!normal_map) {
        return;
    }

    const Color texel = normal_map->sample(hit.uv);
    const auto component = [](double value) { return 2.0 * std::clamp(value, 0.0, 1.0) - 1.0; };
    const Vec3 in_map{component(texel.r), component(texel.g), component(texel.b)};

    // Keep the normal where the new one would not point out of the surface, or where
    // nothing says which way is right.
    const Vec3 normal = hit.shading_normal;
    const Vec3 tangent_u = hit.tangent_u - normal * dot(normal, hit.tangent_u);
    if (!(in_map.z > 0.0 && length(tangent_u) > 0.0)) {
        return;
    }

    // The map's right and up, at right angles to the normal and to each other.
    const Vec3 right = normalized(tangent_u);
    const Vec3 across = cross(normal, right);
    const Vec3 up = dot(across, hit.tangent_v) < 0.0 ? -across : across;
    hit.shading_normal = normalized(right * in_map.x + up * in_map.y + normal * in_map.z);
}

void Scene::add_object(std::unique_ptr<Shape> shape, Material material)
{
    objects.push_back({std::move(shape), std::move(material)});
}

void Scene::add_area_light(const Transform& object_to_world, Color intensity,
                           std::shared_ptr<const Texture> texture)
{
    add_object(std::make_unique<Quad>(object_to_world),
               Material{.ambient = 0.0, .emission = intensity, .texture = std::move(texture)});
}

std::optional<Hit> Scene::closest_hit(const Ray& ray, double t_min, double t_max) const
{
    const SceneObject* closest = nullptr;
    Crossing crossing;
    for (const SceneObject& object : objects) {
        // Shrink the search range so later objects must be nearer to count.
        if (const auto nearer = object.shape->find_crossing(ray, t_min, t_max)) {
            closest = &object;
            crossing = *nearer;
            t_max = nearer->t;
        }
    }
    if (!closest) {
        return std::nullopt;
    }

    Hit hit = closest->shape->hit_at(ray, crossing);
    hit.material = &closest->material;
    closest->material.apply_normal_map(hit);
    return hit;
}

double Scene::visibility(const Ray& ray, double t_min, double t_max) const
{
    double share = 1.0;
    for (const SceneObject& object : objects) {
        // What gets past one hit can meet the same object again.
        double start = t_min;
        while (const auto crossing = object.shape->find_crossing(ray, start, t_max)) {
            if (!object.material.alpha_map) {
                return 0.0;
            }
            share *= 1.0 - object.material.alpha_at(object.shape->hit_at(ray, *crossing).uv);
            if (share == 0.0) {
                return 0.0;
            }
            start = crossing->t;
        }
    }
    return share;
}

}  // namespace lt
