#include "scene/presets.h"

#include "geometry/quad.h"
#include "geometry/sphere.h"

#include <array>
#include <memory>
#include <stdexcept>
#include <string>

namespace lt {
namespace {

constexpr std::array<std::string_view, 2> names{"sphere", "shapes"};

// One white sphere in front of the camera.
Scene make_sphere_scene()
{
    Scene scene;
    scene.camera = Camera({0.0, 0.0, 0.0}, {0.0, 0.0, -1.0}, {0.0, 1.0, 0.0}, 90.0);
    scene.add(std::make_unique<Sphere>(Vec3{0.0, 0.0, -3.0}, 1.0));
    return scene;
}

// A tilted ellipsoid and a round sphere above a square floor.
Scene make_shapes_scene()
{
    Scene scene;
    scene.camera = Camera({0.0, 0.0, 0.0}, {0.0, 0.0, -1.0}, {0.0, 1.0, 0.0}, 66.0);
    scene.ambient_light = {0.75, 0.9, 1.0};

    // The floor is the unit square laid flat and stretched, facing up.
    const Transform floor = Transform::from_axes({4.5, 0.0, 0.0}, {0.0, 0.0, -4.5},
                                                 {0.0, 1.0, 0.0}, {0.0, -1.1, -5.5});
    scene.add(std::make_unique<Quad>(floor), Material{.color = {0.28, 0.28, 0.32}});

    const Transform ellipsoid = Transform::from_axes({1.3, 0.75, 0.0}, {-0.3, 0.52, 0.0},
                                                     {0.0, 0.0, 1.0}, {-0.7, -0.1, -4.2});
    scene.add(std::make_unique<Sphere>(ellipsoid), Material{.color = {0.30, 0.78, 0.82}});

    scene.add(std::make_unique<Sphere>(Vec3{0.92, -0.26, -5.5}, 0.82),
              Material{.color = {1.0, 0.5, 0.15}});
    return scene;
}

}  // namespace

std::span<const std::string_view> scene_names()
{
    return names;
}

Scene make_scene(std::string_view name)
{
    if (name == "sphere") {
        return make_sphere_scene();
    }
    if (name == "shapes") {
        return make_shapes_scene();
    }
    throw std::invalid_argument("Unknown scene '" + std::string{name} + "'");
}

}  // namespace lt
