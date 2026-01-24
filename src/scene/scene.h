#pragma once

#include "geometry/shape.h"
#include "math/color.h"
#include "scene/camera.h"
#include "scene/light.h"
#include "scene/material.h"

#include <memory>
#include <optional>
#include <vector>

namespace lt {

// A surface in the scene: where it is and what it looks like.
struct SceneObject {
    std::unique_ptr<Shape> shape;
    Material material;
};

struct SceneHit {
    Hit hit;
    const SceneObject* object = nullptr;
};

struct Scene {
    Camera camera;
    Color background;  // Seen where a ray leaves the scene.
    Color ambient_light{1.0, 1.0, 1.0};
    std::vector<SceneObject> objects;
    std::vector<PointLight> lights;
    std::vector<AreaLight> area_lights;

    void add(std::unique_ptr<Shape> shape, Material material = {});

    // Add an area light, and an object in its place. Its front shows the light's
    // colours, and its back is black.
    void add_panel(const AreaLight& light);

    // The nearest hit on any object with t_min < t < t_max. Its shading normal has been
    // turned by the object's normal map.
    std::optional<SceneHit> closest_hit(const Ray& ray, double t_min, double t_max) const;

    // The share of light that gets past everything that is hit with t_min < t < t_max.
    // Stops at the first hit that lets nothing through, so it is cheaper than
    // closest_hit.
    double visibility(const Ray& ray, double t_min, double t_max) const;
};

}  // namespace lt
