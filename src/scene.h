#pragma once

#include "object.h"

#include <memory>
#include <optional>
#include <vector>

struct PointLight {
    Vec3 position;
    Rgb color;
};

struct SceneHit {
    Hit hit;
    const Object3D* object;
};

struct Scene {
    Rgb ambient_light{1.0, 1.0, 1.0};
    std::optional<PointLight> light;
    std::vector<std::unique_ptr<Object3D>> objects;

    std::optional<SceneHit> closest_hit(const Ray& ray, double t_min, double t_max) const;
};

enum class ScenePreset {
    sphere,
    ambient,
};

Scene make_scene(ScenePreset preset);
