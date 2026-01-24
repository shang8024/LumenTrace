#include "scene/scene.h"

#include "geometry/quad.h"

#include <algorithm>
#include <utility>

namespace lt {
namespace {

// Turn the shading normal of a hit the way that a normal map says.
void apply_normal_map(const Texture& map, const Ray& ray, Hit& hit)
{
    const Color color = map.at(hit.uv);
    const auto component = [](double value) { return 2.0 * std::clamp(value, 0.0, 1.0) - 1.0; };
    const Vec3 in_map{component(color.r), component(color.g), component(color.b)};

    // Keep the normal where the new one would not point out of the surface, or where
    // nothing says which way is right.
    const Vec3 normal = hit.shading_normal;
    const Vec3 along_u = hit.along_u - normal * dot(normal, hit.along_u);
    if (!(in_map.z > 0.0 && length(along_u) > 0.0)) {
        return;
    }

    // The map's right and up, at right angles to the normal and to each other.
    const Vec3 right = normalized(along_u);
    const Vec3 across = cross(normal, right);
    const Vec3 up = dot(across, hit.along_v) < 0.0 ? -across : across;
    hit.set_shading_normal(normalized(right * in_map.x + up * in_map.y + normal * in_map.z), ray);
}

}  // namespace

void Scene::add(std::unique_ptr<Shape> shape, Material material)
{
    objects.push_back({std::move(shape), material});
}

void Scene::add_panel(const AreaLight& light)
{
    area_lights.push_back(light);
    add(std::make_unique<Quad>(light.placement),
        Material{.ambient = 0.0, .emission = light.intensity, .texture = light.texture});
}

std::optional<SceneHit> Scene::closest_hit(const Ray& ray, double t_min, double t_max) const
{
    std::optional<SceneHit> closest;
    for (const SceneObject& object : objects) {
        // Shrink the search range so later objects must be nearer to count.
        if (const std::optional<Hit> hit = object.shape->intersect(ray, t_min, t_max)) {
            closest = SceneHit{*hit, &object};
            t_max = hit->t;
        }
    }

    if (closest && closest->object->material.normal_map) {
        apply_normal_map(*closest->object->material.normal_map, ray, closest->hit);
    }
    return closest;
}

double Scene::visibility(const Ray& ray, double t_min, double t_max) const
{
    double share = 1.0;
    for (const SceneObject& object : objects) {
        // What gets past one hit can meet the same object again.
        double start = t_min;
        while (const std::optional<Hit> hit = object.shape->intersect(ray, start, t_max)) {
            share *= 1.0 - object.material.alpha_at(hit->uv);
            if (share == 0.0) {
                return 0.0;
            }
            start = hit->t;
        }
    }
    return share;
}

}  // namespace lt
