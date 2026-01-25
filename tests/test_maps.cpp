#include "support.h"

#include "render/integrator.h"
#include "scene/shape.h"
#include "scene/texture.h"

#include <cmath>
#include <memory>
#include <numbers>
#include <optional>

using namespace lt;
using test::nearly_equal;

namespace {

const Ray forward{{0, 0, 0}, {0, 0, -1}};

// An alpha map that is the same everywhere.
std::shared_ptr<const Texture> even_alpha(double alpha)
{
    return std::make_shared<CheckerTexture>(Color{alpha, 0.6, 0.6}, Color{}, 1, 1);
}

// Solid on the left, and a hole on the right. Only the red counts.
std::shared_ptr<const Texture> hole_on_the_right()
{
    return std::make_shared<CheckerTexture>(Color{1, 0, 0}, Color{0, 1, 1}, 2, 1);
}

// The colour that stands for a normal in a normal map.
Color as_color(Vec3 normal)
{
    return {0.5 * (normal.x + 1.0), 0.5 * (normal.y + 1.0), 0.5 * (normal.z + 1.0)};
}

// A normal map that is the same everywhere.
std::shared_ptr<const Texture> even_normal(Color color)
{
    return std::make_shared<CheckerTexture>(color, Color{}, 1, 1);
}

// Where a ray meets a square that is placed by a transform and has a normal map.
Hit hit_on_square(const std::shared_ptr<const Texture>& map, const Transform& object_to_world,
                  const Ray& ray)
{
    Scene scene;
    scene.add_object(std::make_unique<Quad>(object_to_world), Material{.normal_map = map});
    const std::optional<Hit> hit = scene.closest_hit(ray, 0.0, 10.0);
    REQUIRE(hit.has_value());
    return *hit;
}

// The shading normal in the middle of such a square, seen from straight in front of it.
Vec3 turned_normal(Color color, const Transform& object_to_world = {})
{
    const Vec3 front = normalized(object_to_world.normal_to_world({0, 0, 1}));
    return hit_on_square(even_normal(color), object_to_world, {3.0 * front, -front}).shading_normal;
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
    scene.add_object(std::make_unique<Quad>(Transform::translate({0, 0, -1})),
              Material{.color = {1, 0, 0}, .alpha_map = hole_on_the_right()});
    scene.add_object(
        std::make_unique<Quad>(Transform::translate({0, -1, -2}) * Transform::rotate_y(180)),
        Material{.color = {0, 0, 1}});
    const auto seen = [&](const char* integrator, double x, double y) {
        return test::seen(*make_integrator(integrator), scene, {{x, y, 0}, {0, 0, -1}});
    };
    for (const char* const integrator : {"ambient", "whitted"}) {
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
    scene.add_object(std::make_unique<Quad>(Transform::translate({0, 0, -2})),
              Material{.color = {0, 1, 0}, .alpha_map = even_alpha(0.5)});
    scene.add_object(std::make_unique<Quad>(Transform::translate({0, 0, -1})),
              Material{.color = {1, 0, 0}, .alpha_map = even_alpha(0.25)});
    for (const char* const name : {"ambient", "whitted"}) {
        const auto integrator = make_integrator(name, {.max_depth = 0});
        CHECK_COLOR(test::seen(*integrator, scene, forward), 0.25, 0.375, 0.375);
    }
}

TEST_CASE("alpha map: a hole in a ball shows its inside")
{
    // The ball is white on the left, where x is below 0, and there is no right half.
    Scene scene;
    scene.background = {0, 0, 1};
    scene.add_object(std::make_unique<Sphere>(Vec3{0, 0, 0}, 1.0),
              Material{.ambient = 0.0, .diffuse = 1.0, .alpha_map = hole_on_the_right()});
    const Ray from_left{{-3, 0, 0}, {1, 0, 0}};
    const Ray from_right{{3, 0, 0}, {-1, 0, 0}};

    // A lamp on the right shines on the inside, through the hole.
    scene.point_lights = {{.position = {5, 0, 0}}};
    CHECK_COLOR(test::seen(WhittedIntegrator{0}, scene, from_right), 1, 1, 1);
    CHECK_COLOR(test::seen(WhittedIntegrator{0}, scene, from_left), 0, 0, 0);

    scene.point_lights = {{.position = {-5, 0, 0}}};
    CHECK_COLOR(test::seen(WhittedIntegrator{0}, scene, from_right), 0, 0, 0);
    CHECK_COLOR(test::seen(WhittedIntegrator{0}, scene, from_left), 1, 1, 1);
}

TEST_CASE("alpha map: a hole leaves what is seen through it as it is")
{
    // With coloured glass it matters how far the light has come.
    Scene scene;
    scene.background = {1, 1, 1};
    scene.add_object(std::make_unique<Sphere>(Vec3{0, 0, -3}, 2.0),
              Material{.color = {0.5, 0.9, 1.0}, .ambient = 0.0, .transparency = 1.0});
    const Ray ray{{0.5, 0.2, 0}, {0, 0, -1}};
    const Color expected = test::seen(WhittedIntegrator{4}, scene, ray);

    scene.add_object(std::make_unique<Sphere>(Vec3{0, 0, -3}, 1.0),
              Material{.alpha_map = even_alpha(0.0)});
    const Color seen = test::seen(WhittedIntegrator{4}, scene, ray);
    CHECK_COLOR(seen, expected.r, expected.g, expected.b);
}

TEST_CASE("alpha map: each layer lets its share of the light through")
{
    const Ray up{{0, 0, 0}, {0, 1, 0}};
    Scene scene;
    scene.add_object(layer_at(1), Material{.alpha_map = even_alpha(0.25)});
    CHECK_NEAR(scene.visibility(up, 0.0, 9.0), 0.75, 0.0);
    scene.add_object(layer_at(2), Material{.alpha_map = even_alpha(0.5)});
    CHECK_NEAR(scene.visibility(up, 0.0, 9.0), 0.375, 0.0);
    CHECK_NEAR(scene.visibility(up, 1.5, 9.0), 0.5, 0.0);

    // A ball from 3 to 5 has two walls.
    scene.add_object(std::make_unique<Sphere>(Vec3{0, 4, 0}, 1.0),
              Material{.alpha_map = even_alpha(0.5)});
    CHECK_NEAR(scene.visibility(up, 0.0, 4.0), 0.375 * 0.5, 0.0);
    CHECK_NEAR(scene.visibility(up, 0.0, 9.0), 0.375 * 0.25, 0.0);

    scene.add_object(layer_at(6));
    CHECK_NEAR(scene.visibility(up, 0.0, 5.9), 0.375 * 0.25, 0.0);
    CHECK_NEAR(scene.visibility(up, 0.0, 9.0), 0.0, 0.0);
}

TEST_CASE("normal map: it turns the normal to where u and v grow")
{
    const Color right = as_color({0.6, 0, 0.8});
    const Color up = as_color({0, 0.6, 0.8});
    CHECK(nearly_equal(turned_normal(right), {0.6, 0, 0.8}, 1e-15));
    CHECK(nearly_equal(turned_normal(up), {0, 0.6, 0.8}, 1e-15));
    CHECK(nearly_equal(turned_normal(as_color({-0.6, 0, 0.8})), {-0.6, 0, 0.8}, 1e-15));
    CHECK(nearly_equal(turned_normal({0.5, 0.5, 1}), {0, 0, 1}, 0.0));

    // Facing +x, with +z on the left.
    const Transform sideways = Transform::rotate_y(90);
    CHECK(nearly_equal(turned_normal(right, sideways), {0.8, 0, -0.6}, 1e-15));
    CHECK(nearly_equal(turned_normal(up, sideways), {0.8, 0.6, 0}, 1e-15));

    const Transform mirrored = Transform::scale({-1, 1, 1});
    CHECK(nearly_equal(turned_normal(right, mirrored), {-0.6, 0, 0.8}, 1e-15));
    CHECK(nearly_equal(turned_normal(up, mirrored), {0, 0.6, 0.8}, 1e-15));

    // A square that is wider than high, and one whose sides lean over.
    for (const Transform& object_to_world :
         {Transform::scale({3, 1, 1}), Transform::from_axes({1, 0, 0}, {1, 1, 0}, {0, 0, 1})}) {
        CHECK(nearly_equal(turned_normal(right, object_to_world), {0.6, 0, 0.8}, 1e-15));
        CHECK(nearly_equal(turned_normal(up, object_to_world), {0, 0.6, 0.8}, 1e-15));
    }
}

TEST_CASE("normal map: how long its normals are does not matter")
{
    CHECK(nearly_equal(turned_normal(as_color({0.3, 0, 0.4})), {0.6, 0, 0.8}, 1e-15));

    // A value outside the range counts as the nearest one inside.
    CHECK(nearly_equal(turned_normal({5, -2, 9}), normalized({1, -1, 1}), 1e-15));
}

TEST_CASE("normal map: a normal that does not point out of the surface is left out")
{
    for (const Vec3 wrong : {Vec3{0.6, 0, 0}, Vec3{0.6, 0, -0.8}, Vec3{0, 0, -1}, Vec3{}}) {
        CHECK(nearly_equal(turned_normal(as_color(wrong)), {0, 0, 1}, 0.0));
    }
    CHECK(nearly_equal(turned_normal({0, 0, 0}), {0, 0, 1}, 0.0));
}

TEST_CASE("normal map: each place of the surface has its own normal")
{
    const auto map = std::make_shared<CheckerTexture>(as_color({0.6, 0, 0.8}),
                                                    as_color({0, 0.6, 0.8}), 2, 1);
    const Hit left = hit_on_square(map, {}, {{-0.5, 0, 3}, {0, 0, -1}});
    CHECK(nearly_equal(left.shading_normal, {0.6, 0, 0.8}, 1e-15));
    const Hit right = hit_on_square(map, {}, {{0.5, 0, 3}, {0, 0, -1}});
    CHECK(nearly_equal(right.shading_normal, {0, 0.6, 0.8}, 1e-15));
}

TEST_CASE("normal map: the surface itself stays as it is")
{
    const auto map = even_normal(as_color({0.6, 0, 0.8}));
    for (const double side : {1.0, -1.0}) {
        const Hit hit = hit_on_square(map, {}, {{0.5, 0, 3.0 * side}, {0, 0, -side}});
        CHECK(nearly_equal(hit.shading_normal, {0.6, 0, 0.8}, 1e-15));
        CHECK(nearly_equal(hit.geometric_normal, {0, 0, 1}, 0.0));
        CHECK(hit.front_face == (side > 0.0));
        CHECK(nearly_equal(hit.point, {0.5, 0, 0}, 0.0));
    }

    // A ray that comes from the front of the square and from behind the new normal.
    const Vec3 from = normalized({-3, 0, 1});
    const Hit hit = hit_on_square(map, {}, {3.0 * from, -from});
    CHECK(hit.front_face);
    CHECK(nearly_equal(hit.shading_normal, {0.6, 0, 0.8}, 1e-15));
}

TEST_CASE("normal map: a mirror shows things as if it leaned")
{
    // Toward +x by 20 degrees, so light that meets it head on turns by 40.
    const auto leaning = [](double degrees) {
        const double radians = degrees * std::numbers::pi / 180.0;
        return Vec3{std::sin(radians), 0.0, std::cos(radians)};
    };
    Scene scene;
    scene.add_object(std::make_unique<Quad>(Transform{}),
              Material{.reflectivity = 1.0, .normal_map = even_normal(as_color(leaning(20)))});
    scene.add_object(std::make_unique<Sphere>(5.0 * leaning(40), 0.1),
                     Material{.color = {0, 1, 0}});
    const Ray ray{{0, 0, 3}, {0, 0, -1}};
    CHECK_COLOR(test::seen(WhittedIntegrator{1}, scene, ray), 0, 1, 0);
}
