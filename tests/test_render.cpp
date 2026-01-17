#include "support.h"

#include "geometry/cylinder.h"
#include "geometry/quad.h"
#include "geometry/sphere.h"
#include "render/integrator.h"
#include "render/renderer.h"
#include "scene/presets.h"

#include <cmath>
#include <memory>
#include <stdexcept>
#include <string_view>

using namespace lt;

namespace {

// A unit sphere three units in front of a camera with the given field of view.
Scene sphere_ahead(double vertical_fov_degrees)
{
    Scene scene;
    scene.camera = Camera({0, 0, 0}, {0, 0, -1}, {0, 1, 0}, vertical_fov_degrees);
    scene.add(std::make_unique<Sphere>(Vec3{0, 0, -3}, 1.0));
    return scene;
}

bool is_lit(const Color& color)
{
    return color.r > 0.0 || color.g > 0.0 || color.b > 0.0;
}

int lit_pixels_in_row(const Image& image, int y)
{
    int count = 0;
    for (int x = 0; x < image.width(); ++x) {
        count += is_lit(image.at(x, y)) ? 1 : 0;
    }
    return count;
}

int lit_pixels_in_column(const Image& image, int x)
{
    int count = 0;
    for (int y = 0; y < image.height(); ++y) {
        count += is_lit(image.at(x, y)) ? 1 : 0;
    }
    return count;
}

}  // namespace

TEST_CASE("render: the built-in scenes match their reference images")
{
    const AmbientIntegrator ambient;
    CHECK_GOLDEN(render(make_scene("sphere"), ambient, {.width = 64, .height = 64}),
                 "sphere-64.ppm");
    CHECK_GOLDEN(render(make_scene("shapes"), ambient, {.width = 64, .height = 64}),
                 "shapes-64.ppm");
    CHECK_GOLDEN(render(make_scene("primitives"), ambient, {.width = 64, .height = 64}),
                 "primitives-64.ppm");

    // The flat colours above cannot show a wrong normal. These can.
    CHECK_GOLDEN(render(make_scene("primitives"), NormalIntegrator{}, {.width = 64, .height = 64}),
                 "primitives-normals-64.ppm");
    CHECK_GOLDEN(render(make_scene("lights"), PhongIntegrator{}, {.width = 64, .height = 64}),
                 "lights-phong-64.ppm");
}

TEST_CASE("render: a ray goes through the centre of each pixel")
{
    // A single pixel looks straight along the view axis, where a small
    // sphere sits. A ray through the pixel's corner would miss it.
    Scene scene;
    scene.add(std::make_unique<Sphere>(Vec3{0, 0, -3}, 0.1));
    const Image image = render(scene, AmbientIntegrator{}, {.width = 1, .height = 1});
    CHECK(is_lit(image.at(0, 0)));
}

TEST_CASE("render: the first row is the top and the first column is the left")
{
    // The ray through the top right pixel of a 2 x 2 image goes through
    // the centre of this sphere. The other three miss it.
    Scene scene;
    scene.add(std::make_unique<Sphere>(Vec3{2, 2, -4}, 1.2));
    const Image image = render(scene, AmbientIntegrator{}, {.width = 2, .height = 2});
    CHECK(is_lit(image.at(1, 0)));
    CHECK(!is_lit(image.at(0, 0)));
    CHECK(!is_lit(image.at(0, 1)));
    CHECK(!is_lit(image.at(1, 1)));
}

TEST_CASE("render: the sphere's outline has the size geometry predicts")
{
    // Seen from three radii away the outline is a cone of half-angle
    // asin(1/3). On an image plane one unit away its radius is
    // tan(asin(1/3)) = 0.35355, and 90 degrees of view cover two units.
    // 200 pixels then give 35.36 pixels of radius: 35 pixel centres a side.
    const AmbientIntegrator ambient;
    const Image wide_view = render(sphere_ahead(90.0), ambient, {.width = 200, .height = 200});
    CHECK(lit_pixels_in_row(wide_view, 100) == 70);
    CHECK(lit_pixels_in_column(wide_view, 100) == 70);

    // A 60 degree view covers 2 tan(30 degrees) = 1.1547 units, so the
    // radius is 0.35355 / 0.57735 * 100 = 61.24 pixels.
    const Image narrow_view = render(sphere_ahead(60.0), ambient, {.width = 200, .height = 200});
    CHECK(lit_pixels_in_row(narrow_view, 100) == 122);
    CHECK(lit_pixels_in_column(narrow_view, 100) == 122);
}

TEST_CASE("render: a cylinder's outline has the size geometry predicts")
{
    // An upright cylinder of radius 1 four units away. Across, its outline has
    // a half-angle of asin(1/4): tan(asin(1/4)) * 100 = 25.82 pixels. Its
    // nearest point is three units away and the top is one unit up: 33.33.
    Scene scene;
    scene.camera = Camera({0, 0, 0}, {0, 0, -1}, {0, 1, 0}, 90.0);
    scene.add(std::make_unique<Cylinder>(Transform::translate({0, 0, -4})));
    const Image image = render(scene, AmbientIntegrator{}, {.width = 200, .height = 200});
    CHECK(lit_pixels_in_row(image, 100) == 52);
    CHECK(lit_pixels_in_column(image, 100) == 66);
}

TEST_CASE("render: a sphere stays round in an image that is not square")
{
    // Both sides have 50 pixels to the unit: 17.68 pixels of radius.
    const Image image =
        render(sphere_ahead(90.0), AmbientIntegrator{}, {.width = 200, .height = 100});
    CHECK(lit_pixels_in_row(image, 50) == 36);
    CHECK(lit_pixels_in_column(image, 100) == 36);
}

TEST_CASE("render: the image size must be at least one pixel")
{
    const Scene scene = sphere_ahead(90.0);
    const AmbientIntegrator ambient;
    CHECK_THROWS_AS(render(scene, ambient, {.width = 0, .height = 8}), std::invalid_argument);
    CHECK_THROWS_AS(render(scene, ambient, {.width = 8, .height = -1}), std::invalid_argument);
}

TEST_CASE("ambient: colour is material colour x ambient share x ambient light")
{
    Scene scene;
    scene.ambient_light = {1.0, 0.8, 0.5};
    scene.add(std::make_unique<Sphere>(Vec3{0, 0, -3}, 1.0),
              Material{.color = {1.0, 0.5, 0.2}, .ambient = 0.5});

    const AmbientIntegrator ambient;
    CHECK_COLOR(ambient.radiance(scene, {{0, 0, 0}, {0, 0, -1}}), 0.5, 0.2, 0.05);
}

TEST_CASE("ambient: a ray that hits nothing sees the background")
{
    Scene scene = sphere_ahead(90.0);
    scene.background = {0.1, 0.2, 0.3};
    const AmbientIntegrator ambient;
    CHECK_COLOR(ambient.radiance(scene, {{0, 0, 0}, {0, 1, 0}}), 0.1, 0.2, 0.3);
    CHECK_COLOR(ambient.radiance(scene, {{0, 0, 0}, {0, 0, 1}}), 0.1, 0.2, 0.3);  // Behind.
}

TEST_CASE("ambient: the nearest surface hides the ones behind it")
{
    Scene scene;
    scene.add(std::make_unique<Quad>(Transform::translate({0, 0, -5}) * Transform::scale(3.0)),
              Material{.color = {0, 0, 1}});
    scene.add(std::make_unique<Sphere>(Vec3{0, 0, -3}, 1.0), Material{.color = {1, 0, 0}});

    const AmbientIntegrator ambient;
    CHECK_COLOR(ambient.radiance(scene, {{0, 0, 0}, {0, 0, -1}}), 1, 0, 0);
    // Past the sphere's edge the square shows.
    CHECK_COLOR(ambient.radiance(scene, {{0, 0, 0}, normalized({2.5, 0, -5})}), 0, 0, 1);
}

TEST_CASE("normals: each axis has its own colour")
{
    const Scene scene = sphere_ahead(90.0);
    const NormalIntegrator normals;
    // The points of the sphere nearest +z, +x, +y and -x.
    CHECK_COLOR(normals.radiance(scene, {{0, 0, 0}, {0, 0, -1}}), 0.5, 0.5, 1.0);
    CHECK_COLOR(normals.radiance(scene, {{5, 0, -3}, {-1, 0, 0}}), 1.0, 0.5, 0.5);
    CHECK_COLOR(normals.radiance(scene, {{0, 5, -3}, {0, -1, 0}}), 0.5, 1.0, 0.5);
    CHECK_COLOR(normals.radiance(scene, {{-5, 0, -3}, {1, 0, 0}}), 0.0, 0.5, 0.5);
}

TEST_CASE("phong: a ray sees the light its surface sends back along it")
{
    // Both the ray and the lamp are 45 degrees from the floor's normal, on
    // opposite sides, so the ray runs along the mirror direction.
    Scene scene;
    scene.ambient_light = {0.5, 0.5, 0.5};
    scene.lights = {{.position = {-4, 4, 0}, .intensity = {1.0, 0.5, 0.0}}};
    scene.add(std::make_unique<Quad>(Transform::rotate_x(-90)),
              Material{.color = {0.2, 0.4, 0.8}, .ambient = 0.1, .diffuse = 0.5, .specular = 0.3});

    // Ambient 0.05 x colour, diffuse 0.5 cos(45 degrees) x colour x lamp, and
    // the highlight at 0.3 x lamp.
    const double diffuse = 0.5 * std::sqrt(0.5);
    const PhongIntegrator phong;
    const Color seen = phong.radiance(scene, {{2, 2, 0}, normalized({-1, -1, 0})});
    CHECK_COLOR(seen, 0.2 * (0.05 + diffuse) + 0.3, 0.4 * (0.05 + 0.5 * diffuse) + 0.15, 0.04);

    // From the lamp's own side the highlight is far away: cos(90 degrees).
    const Color other_side = phong.radiance(scene, {{-2, 2, 0}, normalized({1, -1, 0})});
    CHECK_COLOR(other_side, 0.2 * (0.05 + diffuse), 0.4 * (0.05 + 0.5 * diffuse), 0.04);
}

TEST_CASE("phong: a ray that hits nothing sees the background")
{
    Scene scene = sphere_ahead(90.0);
    scene.background = {0.1, 0.2, 0.3};
    scene.lights = {{.position = {0, 5, 0}}};
    const PhongIntegrator phong;
    CHECK_COLOR(phong.radiance(scene, {{0, 0, 0}, {0, 1, 0}}), 0.1, 0.2, 0.3);
    CHECK_COLOR(phong.radiance(scene, {{0, 0, 0}, {0, 0, 1}}), 0.1, 0.2, 0.3);  // Behind.
}

TEST_CASE("phong: a lamp at the centre lights the inside of a sphere evenly")
{
    // Every ray from the centre meets the wall head on, and so does the light.
    Scene scene;
    scene.lights = {{.position = {0, 0, 0}}};
    scene.add(std::make_unique<Sphere>(Vec3{0, 0, 0}, 2.0),
              Material{.ambient = 0.0, .diffuse = 0.5, .specular = 0.25});
    const Image image = render(scene, PhongIntegrator{}, {.width = 8, .height = 8});
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            CHECK_COLOR(image.at(x, y), 0.75, 0.75, 0.75);
        }
    }
}

TEST_CASE("phong: both sides of a flat shape can be lit")
{
    // The square faces away from the camera.
    Scene scene;
    scene.add(std::make_unique<Quad>(Transform::translate({0, 0, -3}) * Transform::rotate_y(180)),
              Material{.ambient = 0.1, .diffuse = 0.5});
    const Ray ray{{0, 0, 0}, {0, 0, -1}};
    const PhongIntegrator phong;

    scene.lights = {{.position = {0, 0, 2}}};
    CHECK_COLOR(phong.radiance(scene, ray), 0.6, 0.6, 0.6);
    scene.lights = {{.position = {0, 0, -9}}};
    CHECK_COLOR(phong.radiance(scene, ray), 0.1, 0.1, 0.1);
}

TEST_CASE("phong: a shadow covers the pixels geometry predicts")
{
    // The ball and the lamp are straight above the camera, which looks down
    // at the floor from a height of 1.4. The shadow's radius on the floor is
    // 5 x 0.5 / sqrt(3^2 - 0.5^2) = 0.8452, and 1.4 units cover 100 pixels:
    // 60.37 pixels, so 60 pixel centres a side are dark.
    Scene scene;
    scene.camera = Camera({0, 1.4, 0}, {0, -1, 0}, {0, 0, -1}, 90.0);
    scene.lights = {{.position = {0, 5, 0}}};
    scene.add(std::make_unique<Quad>(Transform::rotate_x(-90) * Transform::scale(10.0)),
              Material{.ambient = 0.0, .diffuse = 1.0});
    scene.add(std::make_unique<Sphere>(Vec3{0, 2, 0}, 0.5));
    const Image image = render(scene, PhongIntegrator{}, {.width = 200, .height = 200});
    CHECK(lit_pixels_in_row(image, 100) == 80);
    CHECK(lit_pixels_in_column(image, 100) == 80);
}

TEST_CASE("phong: a scene with mirror symmetry gives an image with mirror symmetry")
{
    Scene scene = sphere_ahead(60.0);
    scene.objects[0].material = {.ambient = 0.1, .diffuse = 0.6, .specular = 0.4, .shininess = 10};
    scene.lights = {{.position = {-3, 2, 0}}, {.position = {3, 2, 0}}};
    const Image image = render(scene, PhongIntegrator{}, {.width = 32, .height = 32});
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 16; ++x) {
            const Color right = image.at(31 - x, y);
            CHECK_COLOR(image.at(x, y), right.r, right.g, right.b);
        }
    }
    // The lamps are above, so the top of the sphere is brighter than the bottom.
    CHECK(image.at(16, 8).r > image.at(16, 23).r + 0.1);
}

TEST_CASE("presets: every scene renders with every integrator")
{
    for (const std::string_view scene_name : scene_names()) {
        const Scene scene = make_scene(scene_name);
        for (const std::string_view integrator_name : integrator_names()) {
            const std::unique_ptr<Integrator> integrator = make_integrator(integrator_name);
            const Image image = render(scene, *integrator, {.width = 24, .height = 16});
            CHECK(count_non_finite(image) == 0);

            int lit = 0;
            for (int y = 0; y < image.height(); ++y) {
                lit += lit_pixels_in_row(image, y);
            }
            CHECK(lit > 0);
        }
    }
}

TEST_CASE("presets: unknown names are rejected")
{
    CHECK_THROWS_AS(make_scene("no-such-scene"), std::invalid_argument);
    CHECK_THROWS_AS(make_scene(""), std::invalid_argument);
    CHECK_THROWS_AS(make_integrator("no-such-integrator"), std::invalid_argument);
}
