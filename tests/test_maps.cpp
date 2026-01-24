#include "support.h"

#include "geometry/quad.h"
#include "geometry/sphere.h"
#include "render/integrator.h"
#include "scene/texture.h"

#include <memory>

using namespace lt;

namespace {

const Ray forward{{0, 0, 0}, {0, 0, -1}};

// An alpha map that is the same everywhere.
std::shared_ptr<const Texture> even_alpha(double alpha)
{
    return std::make_shared<Checkerboard>(Color{alpha, 0.6, 0.6}, Color{}, 1, 1);
}

// Solid on the left, and a hole on the right. Only the red counts.
std::shared_ptr<const Texture> hole_on_the_right()
{
    return std::make_shared<Checkerboard>(Color{1, 0, 0}, Color{0, 1, 1}, 2, 1);
}

// A square that lies flat, straight above the origin.
std::unique_ptr<Shape> layer_at(double height)
{
    return std::make_unique<Quad>(Transform::translate({0, height, 0}) * Transform::rotate_x(90));
}

}  // namespace

TEST_CASE("alpha map: its red says how much of a surface there is")
{
    const auto alpha_of = [](double red) {
        return Material{.alpha_map = even_alpha(red)}.alpha_at({0.5, 0.5});
    };
    CHECK_NEAR(alpha_of(0.3), 0.3, 0.0);
    CHECK_NEAR(alpha_of(1.5), 1.0, 0.0);
    CHECK_NEAR(alpha_of(-0.5), 0.0, 0.0);
    CHECK_NEAR(Material{}.alpha_at({0.5, 0.5}), 1.0, 0.0);
}

TEST_CASE("alpha map: a hole shows what is behind it")
{
    // A red square, and behind its lower half a blue one that faces away.
    Scene scene;
    scene.background = {0, 1, 0};
    scene.add(std::make_unique<Quad>(Transform::translate({0, 0, -1})),
              Material{.color = {1, 0, 0}, .alpha_map = hole_on_the_right()});
    scene.add(std::make_unique<Quad>(Transform::translate({0, -1, -2}) * Transform::rotate_y(180)),
              Material{.color = {0, 0, 1}});
    const auto seen = [&](const char* integrator, double x, double y) {
        return test::seen(*make_integrator(integrator), scene, {{x, y, 0}, {0, 0, -1}});
    };
    for (const char* const integrator : {"ambient", "phong", "whitted"}) {
        CHECK_COLOR(seen(integrator, -0.5, -0.5), 1, 0, 0);
        CHECK_COLOR(seen(integrator, 0.5, -0.5), 0, 0, 1);
        CHECK_COLOR(seen(integrator, 0.5, 0.5), 0, 1, 0);
    }
    CHECK_COLOR(seen("normals", -0.5, -0.5), 0.5, 0.5, 1);
    CHECK_COLOR(seen("normals", 0.5, -0.5), 0.5, 0.5, 0);
    CHECK_COLOR(seen("normals", 0.5, 0.5), 0, 1, 0);
}

TEST_CASE("alpha map: a surface that is there in part mixes with what is behind it")
{
    // A quarter of what is seen is red. Half of the rest is green, and what is left
    // is blue. Seeing through a surface is not a bounce.
    Scene scene;
    scene.background = {0, 0, 1};
    scene.add(std::make_unique<Quad>(Transform::translate({0, 0, -2})),
              Material{.color = {0, 1, 0}, .alpha_map = even_alpha(0.5)});
    scene.add(std::make_unique<Quad>(Transform::translate({0, 0, -1})),
              Material{.color = {1, 0, 0}, .alpha_map = even_alpha(0.25)});
    for (const char* const name : {"ambient", "phong", "whitted"}) {
        const auto integrator = make_integrator(name, {.max_depth = 0});
        CHECK_COLOR(test::seen(*integrator, scene, forward), 0.25, 0.375, 0.375);
    }
}

TEST_CASE("alpha map: a hole in a ball shows its inside")
{
    // The ball is white on the left, where x is below 0, and there is no right half.
    Scene scene;
    scene.background = {0, 0, 1};
    scene.add(std::make_unique<Sphere>(Vec3{0, 0, 0}, 1.0),
              Material{.ambient = 0.0, .diffuse = 1.0, .alpha_map = hole_on_the_right()});
    const Ray from_left{{-3, 0, 0}, {1, 0, 0}};
    const Ray from_right{{3, 0, 0}, {-1, 0, 0}};

    // A lamp on the right shines on the inside, through the hole.
    scene.lights = {{.position = {5, 0, 0}}};
    CHECK_COLOR(test::seen(PhongIntegrator{}, scene, from_right), 1, 1, 1);
    CHECK_COLOR(test::seen(PhongIntegrator{}, scene, from_left), 0, 0, 0);

    scene.lights = {{.position = {-5, 0, 0}}};
    CHECK_COLOR(test::seen(PhongIntegrator{}, scene, from_right), 0, 0, 0);
    CHECK_COLOR(test::seen(PhongIntegrator{}, scene, from_left), 1, 1, 1);
}

TEST_CASE("alpha map: a hole leaves what is seen through it as it is")
{
    // With coloured glass it matters how far the light has come.
    Scene scene;
    scene.background = {1, 1, 1};
    scene.add(std::make_unique<Sphere>(Vec3{0, 0, -3}, 2.0),
              Material{.color = {0.5, 0.9, 1.0}, .ambient = 0.0, .transparency = 1.0});
    const Ray ray{{0.5, 0.2, 0}, {0, 0, -1}};
    const Color expected = test::seen(WhittedIntegrator{4}, scene, ray);

    scene.add(std::make_unique<Sphere>(Vec3{0, 0, -3}, 1.0),
              Material{.alpha_map = even_alpha(0.0)});
    const Color seen = test::seen(WhittedIntegrator{4}, scene, ray);
    CHECK_COLOR(seen, expected.r, expected.g, expected.b);
}

TEST_CASE("alpha map: each layer lets its share of the light through")
{
    const Ray up{{0, 0, 0}, {0, 1, 0}};
    Scene scene;
    scene.add(layer_at(1), Material{.alpha_map = even_alpha(0.25)});
    CHECK_NEAR(scene.visibility(up, 0.0, 9.0), 0.75, 0.0);
    scene.add(layer_at(2), Material{.alpha_map = even_alpha(0.5)});
    CHECK_NEAR(scene.visibility(up, 0.0, 9.0), 0.375, 0.0);
    CHECK_NEAR(scene.visibility(up, 1.5, 9.0), 0.5, 0.0);

    // A ball from 3 to 5 has two walls.
    scene.add(std::make_unique<Sphere>(Vec3{0, 4, 0}, 1.0),
              Material{.alpha_map = even_alpha(0.5)});
    CHECK_NEAR(scene.visibility(up, 0.0, 4.0), 0.375 * 0.5, 0.0);
    CHECK_NEAR(scene.visibility(up, 0.0, 9.0), 0.375 * 0.25, 0.0);

    scene.add(layer_at(6));
    CHECK_NEAR(scene.visibility(up, 0.0, 5.9), 0.375 * 0.25, 0.0);
    CHECK_NEAR(scene.visibility(up, 0.0, 9.0), 0.0, 0.0);
}
