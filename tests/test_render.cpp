#include "support.h"

#include "core/sampler.h"
#include "io/scene_file.h"
#include "render/integrator.h"
#include "render/renderer.h"
#include "scene/shape.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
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
    scene.add_object(std::make_unique<Sphere>(Vec3{0, 0, -3}, 1.0));
    return scene;
}

// Two facing mirrors, red at z = -1 and green at z = 1, each half a mirror.
Scene facing_mirrors()
{
    Scene scene;
    scene.add_object(std::make_unique<Quad>(Transform::translate({0, 0, -1})),
              Material{.color = {1, 0, 0}, .reflectivity = 0.5});
    scene.add_object(
        std::make_unique<Quad>(Transform::translate({0, 0, 1}) * Transform::rotate_y(180)),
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
        sampler.sample_unit_square(2, [&](double x, double) { numbers.push_back(x); });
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

// Whether a scene has light that the path tracer follows: not ambient light, which is all
// that lights some scenes.
bool lights_paths(const Scene& scene)
{
    return is_lit(scene.background) || !scene.point_lights.empty() ||
           std::any_of(scene.objects().begin(), scene.objects().end(),
                       [](const SceneObject& object) { return object.material.is_emissive(); });
}

}  // namespace

TEST_CASE("render: a ray goes through the centre of each pixel")
{
    // A single pixel looks straight along the view axis, where a small
    // sphere sits. A ray through the pixel's corner would miss it.
    Scene scene;
    scene.add_object(std::make_unique<Sphere>(Vec3{0, 0, -3}, 0.1));
    const Image image = render(scene, AmbientIntegrator{}, {.width = 1, .height = 1});
    CHECK(is_lit(image.at(0, 0)));
}

TEST_CASE("render: the first row is the top and the first column is the left")
{
    // The ray through the top right pixel of a 2 x 2 image goes through
    // the centre of this sphere. The other three miss it.
    Scene scene;
    scene.add_object(std::make_unique<Sphere>(Vec3{2, 2, -4}, 1.2));
    const Image image = render(scene, AmbientIntegrator{}, {.width = 2, .height = 2});
    CHECK(is_lit(image.at(1, 0)));
    CHECK(!is_lit(image.at(0, 0)));
    CHECK(!is_lit(image.at(0, 1)));
    CHECK(!is_lit(image.at(1, 1)));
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

TEST_CASE("render: Sobol samples are spread evenly in a pixel and in what it samples")
{
    // One pixel fills the image plane. Each of its 16 rays is alone in its column, in its
    // row and in its cell when the pixel is cut into 16 columns, 16 rows or 4 x 4 cells.
    const RenderOptions one_pixel{
        .width = 1, .height = 1, .samples_per_pixel = 16, .pattern = SamplePattern::sobol};
    const PointKeeper keeper;
    static_cast<void>(render(Scene{}, keeper, one_pixel));
    REQUIRE(keeper.points.size() == 16);
    std::vector<int> in_column(16, 0);
    std::vector<int> in_row(16, 0);
    std::vector<int> in_cell(16, 0);
    for (const Vec3 point : keeper.points) {
        const double across = (point.x + 1.0) * 0.5;
        const double down = (1.0 - point.y) * 0.5;
        REQUIRE(across >= 0.0 && across < 1.0 && down >= 0.0 && down < 1.0);
        ++in_column[static_cast<std::size_t>(across * 16.0)];
        ++in_row[static_cast<std::size_t>(down * 16.0)];
        const auto cell_row = static_cast<std::size_t>(down * 4.0);
        ++in_cell[cell_row * 4 + static_cast<std::size_t>(across * 4.0)];
    }
    CHECK(in_column == std::vector<int>(16, 1));
    CHECK(in_row == std::vector<int>(16, 1));
    CHECK(in_cell == std::vector<int>(16, 1));

    // Each ray samples a square four times. The 64 samples are one in each 64th of the
    // way across.
    const NumberKeeper numbers;
    static_cast<void>(render(Scene{}, numbers, one_pixel));
    std::vector<double> across = numbers.numbers;
    REQUIRE(across.size() == 64);
    std::sort(across.begin(), across.end());
    for (std::size_t i = 0; i < across.size(); ++i) {
        CHECK(std::floor(across[i] * 64.0) == static_cast<double>(i));
    }

    // The same seed gives the same samples, and no two pixels have the same.
    const RenderOptions many_pixels{
        .width = 8, .height = 8, .samples_per_pixel = 4, .pattern = SamplePattern::sobol};
    const PointKeeper once;
    const PointKeeper again;
    static_cast<void>(render(Scene{}, once, many_pixels));
    static_cast<void>(render(Scene{}, again, many_pixels));
    REQUIRE(once.points.size() == 256);
    std::vector<double> places;
    for (std::size_t i = 0; i < once.points.size(); ++i) {
        CHECK(test::nearly_equal(once.points[i], again.points.at(i), 0.0));
        if (i % 4 == 0) {
            const double place = (once.points[i].x + 1.0) * 4.0;
            places.push_back(place - std::floor(place));
        }
    }
    std::sort(places.begin(), places.end());
    for (std::size_t i = 1; i < places.size(); ++i) {
        CHECK(places[i] - places[i - 1] > 1e-9);
    }
}

TEST_CASE("render: the passes of an image have other samples")
{
    for (const SamplePattern pattern :
         {SamplePattern::jittered, SamplePattern::random, SamplePattern::sobol}) {
        std::vector<double> numbers;
        for (const int pass : {0, 1, 2, 3}) {
            const NumberKeeper keeper;
            static_cast<void>(
                render(Scene{}, keeper,
                       {.width = 8, .height = 4, .pattern = pattern, .pass = pass}));
            numbers.insert(numbers.end(), keeper.numbers.begin(), keeper.numbers.end());
        }
        CHECK(numbers.size() == 4 * 32 * 4);
        std::sort(numbers.begin(), numbers.end());
        CHECK(std::adjacent_find(numbers.begin(), numbers.end()) == numbers.end());
    }
}

TEST_CASE("render: the passes of a Sobol image add up to one with all their samples")
{
    // The lens, the lamp and the bounces all take samples.
    Scene scene = sphere_ahead(60.0);
    scene.camera = Camera({0, 0, 0}, {0, 0, -1}, {0, 1, 0}, 60.0,
                          {.radius = 0.2, .focus_distance = 2.0});
    scene.background = {0.1, 0.2, 0.3};
    scene.add_area_light(Transform::translate({0, 3, -2}) * Transform::rotate_x(90), {4, 3, 2});

    const PathIntegrator path(4);
    const auto picture = [&](int samples, int pass) {
        return render(scene, path,
                      {.width = 12,
                       .height = 8,
                       .samples_per_pixel = samples,
                       .pattern = SamplePattern::sobol,
                       .pass = pass});
    };
    const Image whole = picture(16, 0);
    for (const int samples : {1, 4}) {
        const int passes = 16 / samples;
        std::vector<Image> images;
        for (int pass = 0; pass < passes; ++pass) {
            images.push_back(picture(samples, pass));
        }
        for (int y = 0; y < whole.height(); ++y) {
            for (int x = 0; x < whole.width(); ++x) {
                Color total;
                for (const Image& image : images) {
                    total += image.at(x, y);
                }
                const Color expected = whole.at(x, y);
                CHECK_COLOR(total * (1.0 / passes), expected.r, expected.g, expected.b);
            }
        }
    }
}

TEST_CASE("render: passes count from 0")
{
    CHECK_THROWS_AS(render(Scene{}, AmbientIntegrator{}, {.width = 1, .height = 1, .pass = -1}),
                    std::invalid_argument);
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

TEST_CASE("render: the seed decides the image")
{
    const Scene scene = load_scene(test::scene_path("lights.json"));
    const WhittedIntegrator whitted(0);
    const auto with_seed = [&](std::uint64_t seed) {
        return render(scene, whitted,
                      {.width = 24, .height = 16, .samples_per_pixel = 4, .seed = seed});
    };
    CHECK(same_pixels(with_seed(0), with_seed(0)));
    CHECK(same_pixels(with_seed(3), with_seed(3)));
    CHECK(!same_pixels(with_seed(0), with_seed(3)));
}

TEST_CASE("render: without chance the seed makes no difference")
{
    Scene scene = load_scene(test::scene_path("lights.json"));
    scene.add_area_light(Transform::translate({0, 6, 0}) * Transform::rotate_x(90));
    const auto with_seed = [&](std::uint64_t seed) {
        return render(scene, WhittedIntegrator{0},
                      {.width = 24,
                       .height = 16,
                       .samples_per_pixel = 4,
                       .pattern = SamplePattern::grid,
                       .seed = seed});
    };
    CHECK(same_pixels(with_seed(0), with_seed(3)));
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
    CHECK(grid_side(1) == 1);
    CHECK(grid_side(4) == 2);
    CHECK(grid_side(65536) == 256);
    for (const int samples : {0, -1, -4, 2, 3, 5, 8, 15, 17, 65535}) {
        CHECK(grid_side(samples) == 0);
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
    scene.add_object(std::make_unique<Sphere>(Vec3{0, 0, -3}, 1.0),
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
    scene.add_object(
        std::make_unique<Quad>(Transform::translate({0, 0, -5}) * Transform::scale(3.0)),
        Material{.color = {0, 0, 1}});
    scene.add_object(std::make_unique<Sphere>(Vec3{0, 0, -3}, 1.0), Material{.color = {1, 0, 0}});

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

TEST_CASE("whitted: a ray sees the light its surface sends back along it")
{
    // Both the ray and the lamp are 45 degrees from the floor's normal, on
    // opposite sides, so the ray runs along the mirror direction.
    Scene scene;
    scene.ambient_light = {0.5, 0.5, 0.5};
    scene.point_lights = {{.position = {-4, 4, 0}, .intensity = {1.0, 0.5, 0.0}}};
    scene.add_object(std::make_unique<Quad>(Transform::rotate_x(-90)),
              Material{.color = {0.2, 0.4, 0.8}, .ambient = 0.1, .diffuse = 0.5, .specular = 0.3});

    // Ambient 0.05 x colour, diffuse 0.5 cos(45 degrees) x colour x lamp, and
    // the highlight at 0.3 x lamp.
    const double diffuse = 0.5 * std::sqrt(0.5);
    const WhittedIntegrator whitted(0);
    const Color seen = test::seen(whitted, scene, {{2, 2, 0}, normalized({-1, -1, 0})});
    CHECK_COLOR(seen, 0.2 * (0.05 + diffuse) + 0.3, 0.4 * (0.05 + 0.5 * diffuse) + 0.15, 0.04);

    // From the lamp's own side the highlight is far away: cos(90 degrees).
    const Color other_side = test::seen(whitted, scene, {{-2, 2, 0}, normalized({1, -1, 0})});
    CHECK_COLOR(other_side, 0.2 * (0.05 + diffuse), 0.4 * (0.05 + 0.5 * diffuse), 0.04);
}

TEST_CASE("whitted: a ray that hits nothing sees the background")
{
    Scene scene = sphere_ahead(90.0);
    scene.background = {0.1, 0.2, 0.3};
    scene.point_lights = {{.position = {0, 5, 0}}};
    const WhittedIntegrator whitted(0);
    CHECK_COLOR(test::seen(whitted, scene, {{0, 0, 0}, {0, 1, 0}}), 0.1, 0.2, 0.3);
    CHECK_COLOR(test::seen(whitted, scene, {{0, 0, 0}, {0, 0, 1}}), 0.1, 0.2, 0.3);  // Behind.
}

TEST_CASE("whitted: both sides of a flat shape can be lit")
{
    // The square faces away from the camera.
    Scene scene;
    scene.add_object(
        std::make_unique<Quad>(Transform::translate({0, 0, -3}) * Transform::rotate_y(180)),
        Material{.ambient = 0.1, .diffuse = 0.5});
    const Ray ray{{0, 0, 0}, {0, 0, -1}};
    const WhittedIntegrator whitted(0);

    scene.point_lights = {{.position = {0, 0, 2}}};
    CHECK_COLOR(test::seen(whitted, scene, ray), 0.6, 0.6, 0.6);
    scene.point_lights = {{.position = {0, 0, -9}}};
    CHECK_COLOR(test::seen(whitted, scene, ray), 0.1, 0.1, 0.1);
}

TEST_CASE("whitted: without mirrors and glass the depth makes no difference")
{
    const Scene scene = load_scene(test::scene_path("lights.json"));
    const RenderOptions small{.width = 24, .height = 16};
    CHECK(same_pixels(render(scene, WhittedIntegrator{5}, small),
                      render(scene, WhittedIntegrator{0}, small)));
}

TEST_CASE("whitted: a mirror shows the background once, in proportion")
{
    // One quarter mirror. Its own colour is 0.4 and the background's 0.2, 0.6, 1.
    Scene scene;
    scene.background = {0.2, 0.6, 1.0};
    scene.add_object(std::make_unique<Quad>(Transform::rotate_x(-90)),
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
    scene.add_object(std::make_unique<Quad>(Transform::rotate_y(90) * Transform::scale(10.0)),
              Material{.reflectivity = 1.0});
    scene.add_object(std::make_unique<Sphere>(Vec3{2, 0, -3}, 0.3), Material{.color = {1, 0, 0}});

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
    scene.add_object(std::make_unique<Quad>(Transform::rotate_x(-90)),
                     Material{.ambient = 0.0, .diffuse = 1.0});
    scene.add_object(std::make_unique<Quad>(
        Transform::translate({-50, 1, 0}) * Transform::rotate_x(90) * Transform::scale(50)));
    scene.add_area_light(Transform::translate({0, 100, 0}) * Transform::rotate_x(90));
    const Ray ray{{0.2 / 99.0, 0.5, 0}, {0, -1, 0}};

    CHECK_NEAR(test::seen(WhittedIntegrator{5, 100}, scene, ray).r, 0.6, 1e-3);
    CHECK_NEAR(test::seen(WhittedIntegrator{5, 1}, scene, ray).r, 1.0, 1e-3);
    const auto seen_with = [&](const IntegratorOptions& options) {
        return test::seen(*make_integrator("whitted", options), scene, ray).r;
    };
    CHECK_NEAR(seen_with({.light_samples = 100}), 0.6, 1e-3);
    CHECK_NEAR(seen_with({.light_samples = 1}), 1.0, 1e-3);

    for (const int samples : {0, -1, 2, 15}) {
        CHECK_THROWS_AS((WhittedIntegrator{5, samples}), std::invalid_argument);
    }
}

TEST_CASE("scenes: every scene file renders with every integrator")
{
    for (const auto& entry : std::filesystem::directory_iterator(test::scene_path(""))) {
        if (entry.path().extension() != ".json") {
            continue;
        }
        const Scene scene = load_scene(entry.path());
        for (const std::string_view integrator_name : integrator_names()) {
            const std::unique_ptr<Integrator> integrator = make_integrator(integrator_name);
            const Image image = render(scene, *integrator, {.width = 24, .height = 16});
            CHECK(count_non_finite(image) == 0);

            int lit = 0;
            for (int y = 0; y < image.height(); ++y) {
                lit += lit_pixels_in_row(image, y);
            }
            const bool dark = integrator_name == "path" && !lights_paths(scene);
            CHECK((lit > 0) == !dark);
        }
    }
}

TEST_CASE("integrator: unknown names are rejected")
{
    CHECK_THROWS_AS(make_integrator("no-such-integrator"), std::invalid_argument);
}
