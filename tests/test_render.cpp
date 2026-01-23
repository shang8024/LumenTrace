#include "support.h"

#include "geometry/cylinder.h"
#include "geometry/quad.h"
#include "geometry/sphere.h"
#include "render/integrator.h"
#include "render/renderer.h"
#include "sampling/sampler.h"
#include "scene/presets.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <string_view>
#include <vector>

using namespace lt;
using test::same_pixels;

namespace {

// A unit sphere three units in front of a camera with the given field of view.
Scene sphere_ahead(double vertical_fov_degrees)
{
    Scene scene;
    scene.camera = Camera({0, 0, 0}, {0, 0, -1}, {0, 1, 0}, vertical_fov_degrees);
    scene.add(std::make_unique<Sphere>(Vec3{0, 0, -3}, 1.0));
    return scene;
}

// Two facing mirrors, red at z = -1 and green at z = 1, each half a mirror.
Scene facing_mirrors()
{
    Scene scene;
    scene.add(std::make_unique<Quad>(Transform::translate({0, 0, -1})),
              Material{.color = {1, 0, 0}, .reflectivity = 0.5});
    scene.add(std::make_unique<Quad>(Transform::translate({0, 0, 1}) * Transform::rotate_y(180)),
              Material{.color = {0, 1, 0}, .reflectivity = 0.5});
    return scene;
}

// Keeps the points of the image plane that the rays of a render go through.
// They suit a camera that looks along -z with a field of view of 90 degrees.
class PointKeeper final : public Integrator {
public:
    Color radiance(const Scene&, const Ray& ray, Sampler&) const override
    {
        points.push_back({-ray.direction.x / ray.direction.z,
                          -ray.direction.y / ray.direction.z, 0.0});
        return {};
    }

    mutable std::vector<Vec3> points;
};

// Samples a square four times for each ray, and keeps how far across the samples
// are.
class NumberKeeper final : public Integrator {
public:
    Color radiance(const Scene&, const Ray&, Sampler& sampler) const override
    {
        sampler.sample_square(2, [&](double x, double) { numbers.push_back(x); });
        return {};
    }

    mutable std::vector<double> numbers;
};

// Keeps the points that the rays of a render start at.
class OriginKeeper final : public Integrator {
public:
    Color radiance(const Scene&, const Ray& ray, Sampler&) const override
    {
        origins.push_back(ray.origin);
        return {};
    }

    mutable std::vector<Vec3> origins;
};

// Sees 0.8 units from top to bottom at a distance of 4, where things are sharp.
Camera camera_focused_at_4(double lens_radius)
{
    const double fov = 2.0 * std::atan(0.1) * 180.0 / std::numbers::pi;
    return {{0, 0, 0}, {0, 0, -1}, {0, 1, 0}, fov, {.radius = lens_radius, .focus_distance = 4.0}};
}

// White to the right of a straight edge that crosses the image plane at
// x = 0.3 and leans to the right, and black to its left.
Scene leaning_edge()
{
    Scene scene;
    scene.add(std::make_unique<Quad>(
        Transform::from_axes({10, 0, 0}, {4, 10, 0}, {0, 0, 1}, {10.3, 0, -1})));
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
    CHECK_GOLDEN(render(make_scene("mirror"), WhittedIntegrator{5}, {.width = 64, .height = 64}),
                 "mirror-whitted-64.ppm");
    CHECK_GOLDEN(render(make_scene("mirror"), WhittedIntegrator{5},
                        {.width = 64, .height = 64, .samples_per_pixel = 16}),
                 "mirror-whitted-16-samples-64.ppm");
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

TEST_CASE("render: the samples of a pixel fall one in each cell")
{
    // One pixel fills the image plane. Cut it into 4 x 4 cells.
    const PointKeeper keeper;
    static_cast<void>(render(Scene{}, keeper, {.width = 1, .height = 1, .samples_per_pixel = 16}));
    REQUIRE(keeper.points.size() == 16);

    std::vector<int> samples_in_cell(16, 0);
    std::vector<double> places;
    for (const Vec3 point : keeper.points) {
        const double across = (point.x + 1.0) * 2.0;
        const double down = (1.0 - point.y) * 2.0;
        REQUIRE(across > 0.0 && across < 4.0 && down > 0.0 && down < 4.0);
        const auto column = static_cast<std::size_t>(across);
        const auto row = static_cast<std::size_t>(down);
        samples_in_cell[row * 4 + column] += 1;
        places.push_back(across - std::floor(across));
        places.push_back(down - std::floor(down));
    }
    CHECK(samples_in_cell == std::vector<int>(16, 1));

    // All over the cells, and neither direction follows the other.
    std::sort(places.begin(), places.end());
    CHECK(places.front() < 0.15);
    CHECK(places.back() > 0.85);
    for (std::size_t i = 1; i < places.size(); ++i) {
        CHECK(places[i] - places[i - 1] > 1e-6);
    }
}

TEST_CASE("render: a single sample goes through the centre of its pixel")
{
    const PointKeeper keeper;
    static_cast<void>(render(Scene{}, keeper, {.width = 2, .height = 2, .seed = 5}));
    REQUIRE(keeper.points.size() == 4);
    CHECK(test::nearly_equal(keeper.points[0], {-0.5, 0.5, 0}, 1e-15));
    CHECK(test::nearly_equal(keeper.points[1], {0.5, 0.5, 0}, 1e-15));
    CHECK(test::nearly_equal(keeper.points[2], {-0.5, -0.5, 0}, 1e-15));
    CHECK(test::nearly_equal(keeper.points[3], {0.5, -0.5, 0}, 1e-15));
}

TEST_CASE("render: no two pixels have the same random numbers")
{
    const PointKeeper keeper;
    static_cast<void>(render(Scene{}, keeper, {.width = 8, .height = 8, .samples_per_pixel = 4}));
    REQUIRE(keeper.points.size() == 256);

    // Where in its pixel the first sample of each pixel is.
    std::vector<double> places;
    for (std::size_t i = 0; i < keeper.points.size(); i += 4) {
        const double across = (keeper.points[i].x + 1.0) * 4.0;
        places.push_back(across - std::floor(across));
    }
    std::sort(places.begin(), places.end());
    for (std::size_t i = 1; i < places.size(); ++i) {
        CHECK(places[i] - places[i - 1] > 1e-9);
    }
}

TEST_CASE("render: each sample has its own random numbers for the lighting")
{
    for (const int samples : {1, 16}) {
        const NumberKeeper keeper;
        static_cast<void>(
            render(Scene{}, keeper, {.width = 8, .height = 4, .samples_per_pixel = samples}));
        std::vector<double> numbers = keeper.numbers;
        CHECK(std::ssize(numbers) == 4 * 32 * samples);
        std::sort(numbers.begin(), numbers.end());
        CHECK(std::adjacent_find(numbers.begin(), numbers.end()) == numbers.end());

        const NumberKeeper again;
        static_cast<void>(
            render(Scene{}, again, {.width = 8, .height = 4, .samples_per_pixel = samples}));
        CHECK(again.numbers == keeper.numbers);
    }
}

TEST_CASE("render: the samples are where they are asked to be")
{
    // One pixel fills the image plane, which goes from -1 to 1.
    const auto points = [](SamplePattern pattern, int samples) {
        const PointKeeper keeper;
        static_cast<void>(render(
            Scene{}, keeper,
            {.width = 1, .height = 1, .samples_per_pixel = samples, .pattern = pattern}));
        return keeper.points;
    };
    const std::vector<Vec3> grid = points(SamplePattern::grid, 4);
    REQUIRE(grid.size() == 4);
    CHECK(test::nearly_equal(grid[0], {-0.5, 0.5, 0}, 1e-15));
    CHECK(test::nearly_equal(grid[1], {0.5, 0.5, 0}, 1e-15));
    CHECK(test::nearly_equal(grid[2], {-0.5, -0.5, 0}, 1e-15));
    CHECK(test::nearly_equal(grid[3], {0.5, -0.5, 0}, 1e-15));
    CHECK(!test::nearly_equal(points(SamplePattern::random, 1).at(0), {0, 0, 0}, 1e-3));

    // So are those that an integrator takes.
    const NumberKeeper keeper;
    static_cast<void>(
        render(Scene{}, keeper, {.width = 1, .height = 1, .pattern = SamplePattern::grid}));
    CHECK((keeper.numbers == std::vector<double>{0.25, 0.75, 0.25, 0.75}));
}

TEST_CASE("depth of field: the rays of a pixel come from all over the lens")
{
    Scene scene;
    scene.camera = Camera({0, 0, 0}, {0, 0, -1}, {0, 1, 0}, 90.0, {.radius = 2.0});
    const OriginKeeper keeper;
    static_cast<void>(
        render(scene, keeper, {.width = 8, .height = 8, .samples_per_pixel = 16}));
    REQUIRE(keeper.origins.size() == 64 * 16);
    const auto quarter = [](Vec3 origin) {
        return (origin.x < 0.0 ? 0u : 1u) + (origin.y < 0.0 ? 0u : 2u);
    };
    double farthest = 0.0;
    std::vector<int> first_rays(4, 0);
    for (std::size_t pixel = 0; pixel < 64; ++pixel) {
        // A quarter of them from each quarter of it.
        std::vector<int> rays(4, 0);
        for (std::size_t i = 0; i < 16; ++i) {
            const Vec3 origin = keeper.origins[pixel * 16 + i];
            ++rays[quarter(origin)];
            farthest = std::max(farthest, length(origin));
        }
        CHECK(rays == std::vector<int>(4, 4));
        ++first_rays[quarter(keeper.origins[pixel * 16])];
    }
    CHECK(farthest <= 2.0);
    CHECK(farthest > 1.98);

    // The first ray of each pixel goes through the pixel's upper left corner. It can
    // come from any quarter of the lens.
    for (const int rays : first_rays) {
        CHECK(rays >= 5);
    }

    // A single one comes from its centre.
    const OriginKeeper single;
    static_cast<void>(render(scene, single, {.width = 1, .height = 1}));
    REQUIRE(single.origins.size() == 1);
    CHECK(test::nearly_equal(single.origins[0], {0, 0, 0}, 0.0));
}

TEST_CASE("depth of field: things at the right distance are sharp")
{
    // The leaning edge is at a distance of 1.
    const auto rendered = [](Lens lens) {
        Scene scene = leaning_edge();
        scene.camera = Camera({0, 0, 0}, {0, 0, -1}, {0, 1, 0}, 90.0, lens);
        return render(scene, AmbientIntegrator{},
                      {.width = 32,
                       .height = 32,
                       .samples_per_pixel = 16,
                       .pattern = SamplePattern::grid});
    };
    const Image sharp = rendered({});
    CHECK(same_pixels(rendered({.radius = 0.5, .focus_distance = 1.0}), sharp));
    CHECK(!same_pixels(rendered({.radius = 0.5, .focus_distance = 1.5}), sharp));
}

TEST_CASE("depth of field: a ball is as blurred as geometry predicts")
{
    // At the distance where things are sharp, 80 pixels are one unit. Seen from a
    // point of the lens, the middle of the ball is in front of or behind another
    // point there. These points fill a disc, and the ball covers a smaller one
    // around each of them. So the mean of the squared distances of the light from
    // the middle is half the sum of the squares of the two radii.
    struct Example {
        double distance;
        double ball_radius;
    };
    for (const auto [distance, ball_radius] : {Example{8.0, 0.1}, Example{2.0, 0.05}}) {
        Scene scene;
        scene.camera = camera_focused_at_4(0.2);
        scene.add(std::make_unique<Sphere>(Vec3{0, 0, -distance}, ball_radius));
        const Image image = render(scene, AmbientIntegrator{},
                                   {.width = 64, .height = 64, .samples_per_pixel = 100});

        double light = 0.0;
        double squares = 0.0;
        for (int y = 0; y < 64; ++y) {
            for (int x = 0; x < 64; ++x) {
                const double across = x + 0.5 - 32.0;
                const double down = y + 0.5 - 32.0;
                light += image.at(x, y).r;
                squares += image.at(x, y).r * (across * across + down * down);
            }
        }
        const double blur = 80.0 * 0.2 * std::abs(distance - 4.0) / distance;
        const double ball = 80.0 * ball_radius * 4.0 / distance;
        CHECK_NEAR(squares / light, 0.5 * (blur * blur + ball * ball), 0.02 * blur * blur);

        // The blur spreads the light of the ball and loses none.
        CHECK_NEAR(light, std::numbers::pi * ball * ball, 0.03 * light);
    }
}

TEST_CASE("depth of field: more samples make a blurred edge smooth")
{
    // White on the left and black on the right. From a point of the lens, the edge
    // between them looks up to one pixel off to the left or the right. So 2 / (3 pi) of
    // the rays of a pixel right of the middle hit white. With 1024 rays, the error is
    // about 0.01.
    Scene scene;
    scene.camera =
        Camera({0, 0, 0}, {0, 0, -1}, {0, 1, 0}, 90.0, {.radius = 0.25, .focus_distance = 2.0});
    scene.add(std::make_unique<Quad>(
        Transform::from_axes({5, 0, 0}, {0, 10, 0}, {0, 0, 1}, {-5, 0, -1})));
    const Image image = render(scene, AmbientIntegrator{},
                               {.width = 2, .height = 16, .samples_per_pixel = 1024});
    const double share = 2.0 / (3.0 * std::numbers::pi);
    for (int y = 0; y < 16; ++y) {
        CHECK_NEAR(image.at(0, y).r, 1.0 - share, 0.03);
        CHECK_NEAR(image.at(1, y).r, share, 0.03);
    }
}

TEST_CASE("render: the seed decides the image")
{
    const Scene scene = make_scene("lights");
    const PhongIntegrator phong;
    const auto with_seed = [&](std::uint64_t seed) {
        return render(scene, phong,
                      {.width = 24, .height = 16, .samples_per_pixel = 4, .seed = seed});
    };
    CHECK(same_pixels(with_seed(0), with_seed(0)));
    CHECK(same_pixels(with_seed(3), with_seed(3)));
    CHECK(!same_pixels(with_seed(0), with_seed(3)));
}

TEST_CASE("render: without chance the seed makes no difference")
{
    Scene scene = make_scene("lights");
    scene.add_panel({.placement = Transform::translate({0, 6, 0}) * Transform::rotate_x(90)});
    const auto with_seed = [&](std::uint64_t seed) {
        return render(scene, PhongIntegrator{},
                      {.width = 24,
                       .height = 16,
                       .samples_per_pixel = 4,
                       .pattern = SamplePattern::grid,
                       .seed = seed});
    };
    CHECK(same_pixels(with_seed(0), with_seed(3)));
}

TEST_CASE("render: a pixel on an edge gets the share of it that is covered")
{
    // The edge leaves 35% of the only pixel to its right. With 32 x 32 cells
    // it crosses fewer than 64, and only those can be wrong, so the error is
    // about 0.004. Rays sent anywhere in the pixel would make it 0.015.
    const Scene scene = leaning_edge();
    const AmbientIntegrator ambient;
    double error_sum = 0.0;
    double squares = 0.0;
    for (std::uint64_t seed = 0; seed < 16; ++seed) {
        const Image image = render(
            scene, ambient, {.width = 1, .height = 1, .samples_per_pixel = 1024, .seed = seed});
        const double error = image.at(0, 0).r - 0.35;
        error_sum += error;
        squares += error * error;
    }
    CHECK_NEAR(error_sum / 16, 0.0, 0.002);
    CHECK(std::sqrt(squares / 16) < 0.006);
}

TEST_CASE("render: several samples of one colour average to that colour")
{
    Scene scene;
    scene.background = {0.1, 0.2, 0.7};
    const Image image = render(scene, WhittedIntegrator{5},
                               {.width = 3, .height = 2, .samples_per_pixel = 9});
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            CHECK_COLOR(image.at(x, y), 0.1, 0.2, 0.7);
        }
    }
}

TEST_CASE("render: the number of samples must be a square")
{
    CHECK(samples_per_side(1) == 1);
    CHECK(samples_per_side(4) == 2);
    CHECK(samples_per_side(65536) == 256);
    for (const int samples : {0, -1, -4, 2, 3, 5, 8, 15, 17, 65535}) {
        CHECK(samples_per_side(samples) == 0);
        CHECK_THROWS_AS(render(Scene{}, AmbientIntegrator{},
                               {.width = 1, .height = 1, .samples_per_pixel = samples}),
                        std::invalid_argument);
    }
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
    CHECK_COLOR(test::seen(ambient, scene, {{0, 0, 0}, {0, 0, -1}}), 0.5, 0.2, 0.05);
}

TEST_CASE("ambient: a ray that hits nothing sees the background")
{
    Scene scene = sphere_ahead(90.0);
    scene.background = {0.1, 0.2, 0.3};
    const AmbientIntegrator ambient;
    CHECK_COLOR(test::seen(ambient, scene, {{0, 0, 0}, {0, 1, 0}}), 0.1, 0.2, 0.3);
    CHECK_COLOR(test::seen(ambient, scene, {{0, 0, 0}, {0, 0, 1}}), 0.1, 0.2, 0.3);  // Behind.
}

TEST_CASE("ambient: the nearest surface hides the ones behind it")
{
    Scene scene;
    scene.add(std::make_unique<Quad>(Transform::translate({0, 0, -5}) * Transform::scale(3.0)),
              Material{.color = {0, 0, 1}});
    scene.add(std::make_unique<Sphere>(Vec3{0, 0, -3}, 1.0), Material{.color = {1, 0, 0}});

    const AmbientIntegrator ambient;
    CHECK_COLOR(test::seen(ambient, scene, {{0, 0, 0}, {0, 0, -1}}), 1, 0, 0);
    // Past the sphere's edge the square shows.
    CHECK_COLOR(test::seen(ambient, scene, {{0, 0, 0}, normalized({2.5, 0, -5})}), 0, 0, 1);
}

TEST_CASE("normals: each axis has its own colour")
{
    const Scene scene = sphere_ahead(90.0);
    const NormalIntegrator normals;
    // The points of the sphere nearest +z, +x, +y and -x.
    CHECK_COLOR(test::seen(normals, scene, {{0, 0, 0}, {0, 0, -1}}), 0.5, 0.5, 1.0);
    CHECK_COLOR(test::seen(normals, scene, {{5, 0, -3}, {-1, 0, 0}}), 1.0, 0.5, 0.5);
    CHECK_COLOR(test::seen(normals, scene, {{0, 5, -3}, {0, -1, 0}}), 0.5, 1.0, 0.5);
    CHECK_COLOR(test::seen(normals, scene, {{-5, 0, -3}, {1, 0, 0}}), 0.0, 0.5, 0.5);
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
    const Color seen = test::seen(phong, scene, {{2, 2, 0}, normalized({-1, -1, 0})});
    CHECK_COLOR(seen, 0.2 * (0.05 + diffuse) + 0.3, 0.4 * (0.05 + 0.5 * diffuse) + 0.15, 0.04);

    // From the lamp's own side the highlight is far away: cos(90 degrees).
    const Color other_side = test::seen(phong, scene, {{-2, 2, 0}, normalized({1, -1, 0})});
    CHECK_COLOR(other_side, 0.2 * (0.05 + diffuse), 0.4 * (0.05 + 0.5 * diffuse), 0.04);
}

TEST_CASE("phong: a ray that hits nothing sees the background")
{
    Scene scene = sphere_ahead(90.0);
    scene.background = {0.1, 0.2, 0.3};
    scene.lights = {{.position = {0, 5, 0}}};
    const PhongIntegrator phong;
    CHECK_COLOR(test::seen(phong, scene, {{0, 0, 0}, {0, 1, 0}}), 0.1, 0.2, 0.3);
    CHECK_COLOR(test::seen(phong, scene, {{0, 0, 0}, {0, 0, 1}}), 0.1, 0.2, 0.3);  // Behind.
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
    CHECK_COLOR(test::seen(phong, scene, ray), 0.6, 0.6, 0.6);
    scene.lights = {{.position = {0, 0, -9}}};
    CHECK_COLOR(test::seen(phong, scene, ray), 0.1, 0.1, 0.1);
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

TEST_CASE("whitted: without mirrors it is the same as phong")
{
    const Scene scene = make_scene("lights");
    const RenderSettings small{.width = 24, .height = 16};
    CHECK(same_pixels(render(scene, WhittedIntegrator{5}, small),
                      render(scene, PhongIntegrator{}, small)));
}

TEST_CASE("whitted: a mirror shows the background once, in proportion")
{
    // One quarter mirror. Its own colour is 0.4 and the background's 0.2, 0.6, 1.
    Scene scene;
    scene.background = {0.2, 0.6, 1.0};
    scene.add(std::make_unique<Quad>(Transform::rotate_x(-90)),
              Material{.color = {0.4, 0.4, 0.4}, .reflectivity = 0.25});

    // Both sides of the square are mirrors.
    const WhittedIntegrator whitted(5);
    CHECK_COLOR(test::seen(whitted, scene, {{1, 1, 0}, normalized({-1, -1, 0})}), 0.35, 0.45, 0.55);
    CHECK_COLOR(test::seen(whitted, scene, {{1, -1, 0}, normalized({-1, 1, 0})}), 0.35, 0.45, 0.55);
    CHECK_COLOR(test::seen(whitted, scene, {{1, 1, 0}, {1, 0, 0}}), 0.2, 0.6, 1.0);  // Misses it.
}

TEST_CASE("whitted: a flat mirror shows things as far behind it as they are in front")
{
    // The mirror is the plane x = 0, and the ball's image is at x = -2.
    Scene scene;
    scene.background = {0, 0, 1};
    scene.add(std::make_unique<Quad>(Transform::rotate_y(90) * Transform::scale(10.0)),
              Material{.reflectivity = 1.0});
    scene.add(std::make_unique<Sphere>(Vec3{2, 0, -3}, 0.3), Material{.color = {1, 0, 0}});

    // Aim at the middle of the image, then just inside and just past its edge.
    const WhittedIntegrator whitted(5);
    const Vec3 eye{1, 0, 0};
    const auto toward = [&](Vec3 target) { return Ray{eye, normalized(target - eye)}; };
    CHECK_COLOR(test::seen(whitted, scene, toward({-2, 0, -3})), 1, 0, 0);
    for (const double side : {-1.0, 1.0}) {
        CHECK_COLOR(test::seen(whitted, scene, toward({-2, 0.299 * side, -3})), 1, 0, 0);
        CHECK_COLOR(test::seen(whitted, scene, toward({-2, 0.303 * side, -3})), 0, 0, 1);
    }
}

TEST_CASE("whitted: a perfect mirror ball takes the colour of what surrounds it")
{
    // One bounce must be enough to get away from the ball.
    Scene scene = sphere_ahead(60.0);
    scene.background = {0.2, 0.4, 0.6};
    scene.objects[0].material = {.reflectivity = 1.0};
    const Image image = render(scene, WhittedIntegrator{1}, {.width = 64, .height = 64});
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            CHECK_COLOR(image.at(x, y), 0.2, 0.4, 0.6);
        }
    }
}

TEST_CASE("whitted: the depth limits the bounces between two mirrors")
{
    // Each mirror gives half its own colour and half of what it shows. The
    // last one within the limit gives its own colour alone.
    const Scene scene = facing_mirrors();
    const Ray ray{{0, 0, 0}, {0, 0, -1}};
    CHECK_COLOR(test::seen(WhittedIntegrator{0}, scene, ray), 1, 0, 0);
    CHECK_COLOR(test::seen(WhittedIntegrator{1}, scene, ray), 0.5, 0.5, 0);
    CHECK_COLOR(test::seen(WhittedIntegrator{2}, scene, ray), 0.75, 0.25, 0);
    CHECK_COLOR(test::seen(WhittedIntegrator{3}, scene, ray), 0.625, 0.375, 0);
    // Endless bounces would give red 1/2 + 1/8 + 1/32 + ... = 2/3.
    CHECK_COLOR(test::seen(WhittedIntegrator{64}, scene, ray), 2.0 / 3, 1.0 / 3, 0);

    CHECK_THROWS_AS(WhittedIntegrator{-1}, std::invalid_argument);
}

TEST_CASE("whitted: the options set the depth")
{
    const Scene scene = facing_mirrors();
    const Ray ray{{0, 0, 0}, {0, 0, -1}};
    const auto seen_with = [&](const IntegratorOptions& options) {
        return test::seen(*make_integrator("whitted", options), scene, ray);
    };
    CHECK_COLOR(seen_with({.max_depth = 0}), 1, 0, 0);
    CHECK_COLOR(seen_with({.max_depth = 2}), 0.75, 0.25, 0);
    CHECK_THROWS_AS(make_integrator("whitted", {.max_depth = -1}), std::invalid_argument);

    // Five bounces unless told otherwise: 1/2 + 1/8 + 1/32 red.
    CHECK_COLOR(seen_with({}), 0.65625, 0.34375, 0);
}

TEST_CASE("light samples: an integrator takes as many as it is told to")
{
    // A wall hides two fifths of a lamp from a point of the floor, but not its
    // centre. The lamp is 100 up and 2 wide. The wall is 1 up and ends at x = 0.
    Scene scene;
    scene.add(std::make_unique<Quad>(Transform::rotate_x(-90)),
              Material{.ambient = 0.0, .diffuse = 1.0});
    scene.add(std::make_unique<Quad>(Transform::translate({-50, 1, 0}) * Transform::rotate_x(90) *
                                     Transform::scale(50)));
    scene.area_lights = {
        {.placement = Transform::translate({0, 100, 0}) * Transform::rotate_x(90)}};
    const Ray ray{{0.2 / 99.0, 0.5, 0}, {0, -1, 0}};

    CHECK_NEAR(test::seen(PhongIntegrator{100}, scene, ray).r, 0.6, 1e-3);
    CHECK_NEAR(test::seen(WhittedIntegrator{5, 100}, scene, ray).r, 0.6, 1e-3);
    CHECK_NEAR(test::seen(PhongIntegrator{1}, scene, ray).r, 1.0, 1e-3);
    CHECK_NEAR(test::seen(WhittedIntegrator{5, 1}, scene, ray).r, 1.0, 1e-3);
    for (const std::string_view name : {"phong", "whitted"}) {
        const auto seen = [&](int samples) {
            return test::seen(*make_integrator(name, {.light_samples = samples}), scene, ray).r;
        };
        CHECK_NEAR(seen(100), 0.6, 1e-3);
        CHECK_NEAR(seen(1), 1.0, 1e-3);
    }

    for (const int samples : {0, -1, 2, 15}) {
        CHECK_THROWS_AS(PhongIntegrator{samples}, std::invalid_argument);
        CHECK_THROWS_AS((WhittedIntegrator{5, samples}), std::invalid_argument);
    }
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
