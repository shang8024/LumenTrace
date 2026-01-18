#include "scene/presets.h"

#include "geometry/cylinder.h"
#include "geometry/quad.h"
#include "geometry/sphere.h"

#include <array>
#include <memory>
#include <stdexcept>
#include <string>

namespace lt {
namespace {

constexpr std::array<std::string_view, 5> names{"sphere", "shapes", "primitives", "lights",
                                                "mirror"};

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

struct PrimitiveMaterials {
    Material floor;
    Material sphere;
    Material cylinder;
    Material ellipsoid;
};

// A sphere, a cylinder and a leaning ellipsoid standing on a square floor.
Scene arrange_primitives(const PrimitiveMaterials& materials)
{
    Scene scene;
    scene.camera = Camera({0.0, 3.0, 6.0}, {0.0, -2.4, -6.2}, {0.0, 1.0, 0.0}, 40.0);
    scene.background = {0.08, 0.10, 0.14};

    const Transform floor = Transform::from_axes({3.2, 0.0, 0.0}, {0.0, 0.0, -3.2},
                                                 {0.0, 1.0, 0.0}, {0.0, 0.0, -0.4});
    scene.add(std::make_unique<Quad>(floor), materials.floor);

    scene.add(std::make_unique<Sphere>(Vec3{-1.3, 0.75, 0.2}, 0.75), materials.sphere);

    const Transform cylinder =
        Transform::translate({0.15, 0.8, -1.0}) * Transform::scale({0.6, 0.8, 0.6});
    scene.add(std::make_unique<Cylinder>(cylinder), materials.cylinder);

    const Transform ellipsoid = Transform::translate({1.35, 0.48, 0.35}) *
                                Transform::rotate_y(-20) * Transform::rotate_z(25) *
                                Transform::scale({0.75, 0.40, 0.45});
    scene.add(std::make_unique<Sphere>(ellipsoid), materials.ellipsoid);
    return scene;
}

// The primitives in flat colours.
Scene make_primitives_scene()
{
    return arrange_primitives({
        .floor = {.color = {0.42, 0.42, 0.46}},
        .sphere = {.color = {0.95, 0.45, 0.20}},
        .cylinder = {.color = {0.35, 0.70, 0.45}},
        .ellipsoid = {.color = {0.30, 0.60, 0.90}},
    });
}

// The primitives under a warm lamp on the left and a dim cool one on the right.
Scene make_lights_scene()
{
    Scene scene = arrange_primitives({
        .floor = {.color = {0.60, 0.60, 0.64}, .ambient = 0.10, .diffuse = 0.80},
        .sphere = {.color = {0.95, 0.40, 0.15},
                   .ambient = 0.10,
                   .diffuse = 0.75,
                   .specular = 0.50,
                   .shininess = 60.0},
        .cylinder = {.color = {0.30, 0.70, 0.40},
                     .ambient = 0.10,
                     .diffuse = 0.80,
                     .specular = 0.20,
                     .shininess = 15.0},
        .ellipsoid = {.color = {0.25, 0.55, 0.95},
                      .ambient = 0.10,
                      .diffuse = 0.75,
                      .specular = 0.60,
                      .shininess = 120.0},
    });
    scene.lights = {
        {.position = {-3.5, 5.0, 3.5}, .intensity = {1.00, 0.92, 0.80}},
        {.position = {4.0, 3.0, 2.5}, .intensity = {0.30, 0.36, 0.48}},
    };
    return scene;
}

// The primitives on a floor that is part mirror, with a mirror ball.
Scene make_mirror_scene()
{
    Scene scene = arrange_primitives({
        .floor = {.color = {0.35, 0.36, 0.40},
                  .ambient = 0.10,
                  .diffuse = 0.80,
                  .reflectivity = 0.40},
        .sphere = {.color = {0.95, 0.75, 0.40},
                   .ambient = 0.10,
                   .diffuse = 0.60,
                   .specular = 0.90,
                   .shininess = 250.0,
                   .reflectivity = 0.70},
        .cylinder = {.color = {0.85, 0.25, 0.15},
                     .ambient = 0.10,
                     .diffuse = 0.85,
                     .specular = 0.25,
                     .shininess = 20.0},
        .ellipsoid = {.color = {0.15, 0.45, 0.85},
                      .ambient = 0.10,
                      .diffuse = 0.80,
                      .specular = 0.70,
                      .shininess = 120.0,
                      .reflectivity = 0.15},
    });
    scene.background = {0.35, 0.50, 0.70};
    scene.lights = {
        {.position = {-3.5, 5.0, 3.5}, .intensity = {0.85, 0.80, 0.72}},
        {.position = {4.0, 3.0, 2.5}, .intensity = {0.30, 0.34, 0.42}},
    };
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
    if (name == "primitives") {
        return make_primitives_scene();
    }
    if (name == "lights") {
        return make_lights_scene();
    }
    if (name == "mirror") {
        return make_mirror_scene();
    }
    throw std::invalid_argument("Unknown scene '" + std::string{name} + "'");
}

}  // namespace lt
