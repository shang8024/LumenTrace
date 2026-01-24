#include "scene/scene.h"

#include "geometry/quad.h"

#include <utility>

namespace lt {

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
