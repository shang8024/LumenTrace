#include "scene.h"

std::optional<SceneHit> Scene::closest_hit(const Ray& ray, double t_min, double t_max) const
{
    std::optional<SceneHit> closest;
    for (const auto& object : objects) {
        if (const auto hit = object->intersect(ray, t_min, t_max)) {
            closest = SceneHit{*hit, object.get()};
            t_max = hit->t;
        }
    }

    return closest;
}

Scene make_scene(ScenePreset preset)
{
    Scene scene{};
    if (preset == ScenePreset::sphere) {
        // A white sphere under white ambient light gives the original silhouette.
        scene.objects.push_back(std::make_unique<Sphere>(Vec3{0.0, 0.0, 3.0}, 1.0));
        return scene;
    }

    // Set up one point light, two spheres, and a square stretched into a floor.
    constexpr Rgb light_color{0.75, 0.9, 1.0};
    scene.ambient_light = light_color;
    scene.light = PointLight{.position = {-3.0, 5.0, -2.0}, .color = light_color};

    const AffineTransform floor_transform({4.5, 0.0, 0.0}, {0.0, 0.0, -4.5},
                                          {0.0, 1.0, 0.0}, {0.0, -1.1, 5.5});
    scene.objects.push_back(std::make_unique<Plane>(floor_transform,
        Material{.color = {0.28, 0.28, 0.32}, .ambient = 1.0}));

    const AffineTransform left_transform({1.3, 0.75, 0.0}, {-0.3, 0.52, 0.0},
                                         {0.0, 0.0, 1.0}, {-0.7, -0.1, 4.2});
    scene.objects.push_back(std::make_unique<Sphere>(left_transform,
        Material{.color = {0.30, 0.78, 0.82}, .ambient = 1.0}));

    scene.objects.push_back(std::make_unique<Sphere>(Vec3{0.92, -0.26, 5.5}, 0.82,
        Material{.color = {1.0, 0.5, 0.15}, .ambient = 1.0}));
    return scene;
}
