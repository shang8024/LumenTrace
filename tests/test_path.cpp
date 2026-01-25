#include "support.h"

#include "core/optics.h"
#include "render/integrator.h"
#include "scene/shape.h"
#include "scene/texture.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <string_view>

using namespace lt;

namespace {

const Ray forward{{0, 0, 0}, {0, 0, -1}};

// What many paths along one ray see.
struct Estimate {
    Color mean;
    Color deviation;  // How far one path is from the mean: the standard deviation.
    int paths = 0;
};

// Each path has random numbers of its own, and the seed is fixed. So a check of an
// estimate passes always or never.
Estimate estimate(const Integrator& integrator, const Scene& scene, const Ray& ray,
                  int paths = 40000)
{
    Sampler sampler(SamplePattern::random, 1);
    Color sum;
    Color sum_of_squares;
    for (int i = 0; i < paths; ++i) {
        const Color seen = integrator.radiance(scene, ray, sampler);
        REQUIRE(is_finite(seen) && seen.r >= 0.0 && seen.g >= 0.0 && seen.b >= 0.0);
        sum += seen;
        sum_of_squares += seen * seen;
    }

    const Color mean = sum * (1.0 / paths);
    const Color variance = sum_of_squares * (1.0 / paths) - mean * mean;
    const auto root = [](double value) { return std::sqrt(std::max(0.0, value)); };
    return {mean, {root(variance.r), root(variance.g), root(variance.b)}, paths};
}

// The mean of so many paths is off by about deviation / sqrt(paths). It is off by four
// times as much once in 16,000 times.
void check_mean(const Estimate& estimate, Color expected)
{
    const double scale = 4.0 / std::sqrt(estimate.paths);
    CHECK_NEAR(estimate.mean.r, expected.r, scale * estimate.deviation.r + 1e-9);
    CHECK_NEAR(estimate.mean.g, expected.g, scale * estimate.deviation.g + 1e-9);
    CHECK_NEAR(estimate.mean.b, expected.b, scale * estimate.deviation.b + 1e-9);
}

// A room that light cannot leave: a cube from -1 to 1 whose six walls face inward. The
// walls are larger than the room, so that no ray slips out between two of them.
Scene closed_room(const Material& wall)
{
    const Transform turns[] = {
        Transform{},               // The wall at z = -1.
        Transform::rotate_y(180),  // z = 1.
        Transform::rotate_y(90),   // x = -1.
        Transform::rotate_y(-90),  // x = 1.
        Transform::rotate_x(-90),  // y = -1.
        Transform::rotate_x(90),   // y = 1.
    };
    Scene scene;
    for (const Transform& turn : turns) {
        scene.add_object(std::make_unique<Quad>(turn * Transform::translate({0, 0, -1}) *
                                                Transform::scale(2.0)),
                         wall);
    }
    return scene;
}

const PathStrategy both_strategies[] = {PathStrategy::uniform, PathStrategy::cosine};

// 1 + ratio + ratio^2 + ... + ratio^last.
double geometric_sum(double ratio, int last)
{
    return (1.0 - std::pow(ratio, last + 1)) / (1.0 - ratio);
}

}  // namespace

TEST_CASE("path: a ray that hits nothing sees the background")
{
    Scene scene;
    scene.background = {0.2, 0.4, 0.6};
    CHECK_COLOR(test::seen(PathIntegrator{0}, scene, forward), 0.2, 0.4, 0.6);
    CHECK_COLOR(test::seen(PathIntegrator{5}, scene, forward), 0.2, 0.4, 0.6);
}

TEST_CASE("path: a surface gives off light from its front only")
{
    // A lamp that faces the viewer. Its surface is black, so the light of the background
    // does not come back from either side of it.
    Scene scene;
    scene.background = {0.5, 0.5, 0.5};
    scene.add_area_light(Transform::translate({0, 0, -1}), {3, 2, 1});
    const Ray from_behind{{0, 0, -2}, {0, 0, 1}};
    for (const int depth : {0, 5}) {
        const PathIntegrator integrator(depth);
        CHECK_COLOR(test::seen(integrator, scene, forward), 3, 2, 1);
        CHECK_COLOR(test::seen(integrator, scene, from_behind), 0, 0, 0);
    }
}

TEST_CASE("path: in even light a surface is as bright as its albedo")
{
    // The white furnace. Light of 1 arrives from everywhere, and a ball is never in its
    // own way. A surface that scatters light evenly then sends back
    //   albedo / pi * integral of cos(angle to the normal) = albedo,
    // which is color * diffuse here: (0.9, 0.5, 0.2) * 0.8.
    Scene scene;
    scene.background = {1, 1, 1};
    scene.add_object(std::make_unique<Sphere>(Vec3{0, 0, -3}, 1.0),
                     Material{.color = {0.9, 0.5, 0.2}, .diffuse = 0.8});
    const Ray near_the_rim{{0, 0, 0}, normalized(Vec3{0.9, 0, -3})};
    for (const Ray& ray : {forward, near_the_rim}) {
        // A path in a direction that is as likely as any other sees 2 * albedo * cos, and
        // the cosine is anything from 0 to 1, each as likely. So paths are
        // albedo / sqrt(3) apart.
        const Estimate even = estimate(PathIntegrator{5, PathStrategy::uniform}, scene, ray);
        check_mean(even, {0.72, 0.4, 0.16});
        CHECK_NEAR(even.deviation.r, 0.72 / std::sqrt(3.0), 0.01);

        // Directions that are as likely as their cosine is large all bring the same.
        const Estimate weighted = estimate(PathIntegrator{5, PathStrategy::cosine}, scene, ray);
        check_mean(weighted, {0.72, 0.4, 0.16});
        CHECK_NEAR(weighted.deviation.r, 0.0, 1e-6);
    }
}

TEST_CASE("path: both sides of a flat shape scatter light")
{
    Scene scene;
    scene.background = {1, 1, 1};
    scene.add_object(std::make_unique<Quad>(Transform::translate({0, 0, -1})),
                     Material{.color = {0.5, 0.25, 1.0}, .diffuse = 0.5});
    const PathIntegrator integrator(5);
    check_mean(estimate(integrator, scene, forward), {0.25, 0.125, 0.5});
    check_mean(estimate(integrator, scene, {{0, 0, -2}, {0, 0, 1}}), {0.25, 0.125, 0.5});
}

TEST_CASE("path: chance decides which share of a surface a path meets")
{
    // A quarter of the ball is mirror, and the rest scatters 0.8 of the light. In even
    // light a mirror sends on all that meets it, so the ball is 1/4 + 3/4 * 0.8 bright.
    Scene scene;
    scene.background = {1, 1, 1};
    scene.add_object(std::make_unique<Sphere>(Vec3{0, 0, -3}, 1.0),
                     Material{.diffuse = 0.8, .reflectivity = 0.25});
    for (const PathStrategy strategy : both_strategies) {
        check_mean(estimate(PathIntegrator{5, strategy}, scene, forward), {0.85, 0.85, 0.85});
    }
}

TEST_CASE("path: a highlight sends on its share of even light")
{
    // Of the light from a direction, a highlight sends to the viewer
    //   specular / pi * cos^shininess(angle to the mirror direction) * cos(angle to the normal),
    // where the mirror direction is where a mirror would send the viewer's line of sight.
    // A viewer straight above has the normal as mirror direction, and then light of 1 from
    // everywhere gives
    //   2 * specular / (shininess + 2).
    struct Case {
        Material material;
        double expected;
    };
    const Case cases[] = {
        {{.specular = 0.6, .shininess = 10.0}, 0.1},
        // A shininess of 0 spreads the highlight evenly, as a diffuse surface does.
        {{.specular = 0.6, .shininess = 0.0}, 0.6},
        // With a diffuse part, and with a mirror share of 1/4 on top: 1/4 + 3/4 * 0.6.
        {{.diffuse = 0.5, .specular = 0.6, .shininess = 10.0}, 0.6},
        {{.diffuse = 0.5, .specular = 0.6, .shininess = 10.0, .reflectivity = 0.25}, 0.7},
    };
    const Ray down{{0, 1, 0}, {0, -1, 0}};
    for (const Case& each : cases) {
        Scene scene;
        scene.background = {1, 1, 1};
        scene.add_object(std::make_unique<Quad>(Transform::rotate_x(-90)), each.material);
        for (const PathStrategy strategy : both_strategies) {
            check_mean(estimate(PathIntegrator{5, strategy}, scene, down),
                       {each.expected, each.expected, each.expected});
        }
    }
}

TEST_CASE("path: a highlight seen from the side loses the light that would go into the surface")
{
    // With a shininess of 1 the highlight is the cosine of the angle to the mirror
    // direction. When that direction is at an angle t to the normal, light of 1 from all
    // the directions above the surface gives
    //   specular * 2/3 * (sin t + (pi - t) * cos t) / pi,
    // which is 2/3 * specular from straight above and less from the side: the part of the
    // highlight that points into the surface brings nothing.
    Scene scene;
    scene.background = {1, 1, 1};
    scene.add_object(std::make_unique<Quad>(Transform::rotate_x(-90)),
                     Material{.specular = 0.9, .shininess = 1.0});
    for (const double degrees : {0.0, 60.0, 85.0}) {
        const double t = degrees * std::numbers::pi / 180.0;
        const Ray ray{{-std::sin(t), std::cos(t), 0}, {std::sin(t), -std::cos(t), 0}};
        const double expected = 0.9 * 2.0 / 3.0 *
                                (std::sin(t) + (std::numbers::pi - t) * std::cos(t)) /
                                std::numbers::pi;
        for (const PathStrategy strategy : both_strategies) {
            check_mean(estimate(PathIntegrator{5, strategy}, scene, ray),
                       {expected, expected, expected});
        }
    }
}

TEST_CASE("path: a highlight shows a lamp that is around the mirror direction")
{
    // From the surface, a ball is a cone of directions: all that are less than some angle
    // a from the one to its centre. Here the ball is a lamp of radius 2.5 whose centre is
    // 5 away along the mirror direction, so a is 30 degrees. When the mirror direction is
    // at an angle t to the normal and the cone is all above the surface, the lamp's light
    // comes back as
    //   2 * specular / (shininess + 2) * (1 - cos^(shininess + 2) a) * cos t
    // from the highlight, and as albedo * sin^2 a * cos t from the diffuse part.
    const Color emission{2.0, 1.0, 0.5};
    const double from_highlight = 2.0 * 0.6 / 12.0 * (1.0 - std::pow(0.75, 6.0));
    const double from_diffuse = 0.5 * 0.25;
    for (const double degrees : {0.0, 45.0}) {
        const double t = degrees * std::numbers::pi / 180.0;
        const Ray ray{{-std::sin(t), std::cos(t), 0}, {std::sin(t), -std::cos(t), 0}};
        const Vec3 mirror_direction{std::sin(t), std::cos(t), 0};

        Scene shiny;
        shiny.add_object(std::make_unique<Quad>(Transform::rotate_x(-90)),
                         Material{.specular = 0.6, .shininess = 10.0});
        shiny.add_object(std::make_unique<Sphere>(mirror_direction * 5.0, 2.5),
                         Material{.emission = emission});
        const Estimate even = estimate(PathIntegrator{5, PathStrategy::uniform}, shiny, ray);
        const Estimate by_lobe = estimate(PathIntegrator{5, PathStrategy::cosine}, shiny, ray);
        check_mean(even, emission * (from_highlight * std::cos(t)));
        check_mean(by_lobe, emission * (from_highlight * std::cos(t)));

        // Paths that mostly go where the highlight is bright are closer to each other.
        CHECK(by_lobe.deviation.r < 0.5 * even.deviation.r);

        Scene both;
        both.add_object(std::make_unique<Quad>(Transform::rotate_x(-90)),
                        Material{.diffuse = 0.5, .specular = 0.6, .shininess = 10.0});
        both.add_object(std::make_unique<Sphere>(mirror_direction * 5.0, 2.5),
                        Material{.emission = emission});
        for (const PathStrategy strategy : both_strategies) {
            check_mean(estimate(PathIntegrator{5, strategy}, both, ray),
                       emission * ((from_highlight + from_diffuse) * std::cos(t)));
        }
    }
}

TEST_CASE("path: a mirror shows what is in front of it")
{
    // The viewer looks at a mirror, and a lamp behind the viewer faces it.
    Scene scene;
    scene.add_object(std::make_unique<Quad>(Transform::translate({0, 0, -1})),
                     Material{.reflectivity = 1.0});
    scene.add_area_light(Transform::translate({0, 0, 1}) * Transform::rotate_y(180), {3, 2, 1});
    CHECK_COLOR(test::seen(PathIntegrator{1}, scene, forward), 3, 2, 1);

    // Going on from a mirror is a bounce.
    CHECK_COLOR(test::seen(PathIntegrator{0}, scene, forward), 0, 0, 0);

    // Half a mirror shows the lamp to half of the paths. The other half is black.
    Scene dim;
    dim.add_object(std::make_unique<Quad>(Transform::translate({0, 0, -1})),
                   Material{.reflectivity = 0.5});
    dim.add_area_light(Transform::translate({0, 0, 1}) * Transform::rotate_y(180), {3, 2, 1});
    check_mean(estimate(PathIntegrator{5}, dim, forward), {1.5, 1.0, 0.5});
}

TEST_CASE("path: a clear glass ball cannot be seen when all around it looks the same")
{
    // Whatever the glass does not reflect it lets through, so no light is lost. A path
    // may take any number of bounces inside the ball.
    for (const double ior : {1.0, 1.5, 2.4}) {
        Scene scene;
        scene.background = {1.0, 0.5, 0.25};
        scene.add_object(std::make_unique<Sphere>(Vec3{0, 0, -3}, 1.0),
                         Material{.transparency = 1.0, .ior = ior});
        for (double offset = 0.0; offset < 0.95; offset += 0.3) {
            const Ray ray{{offset, 0, 0}, {0, 0, -1}};
            const Estimate seen = estimate(PathIntegrator{1000000}, scene, ray, 2000);
            check_mean(seen, {1.0, 0.5, 0.25});
            CHECK_NEAR(seen.deviation.r, 0.0, 1e-6);
        }
    }
}

TEST_CASE("path: glass reflects as many paths as Fresnel's equations say")
{
    // A pane of glass lies under a wide lamp, and beyond it is the dark. The viewer looks
    // at it 80 degrees from straight down. Glass with an index of 1.5 reflects 0.388 of
    // such light, and that share of the paths sees the lamp.
    Scene scene;
    scene.add_object(std::make_unique<Quad>(Transform::rotate_x(-90)),
                     Material{.transparency = 1.0, .ior = 1.5});
    scene.add_area_light(
        Transform::translate({0, 10, 0}) * Transform::rotate_x(90) * Transform::scale(1000.0),
        {1, 1, 1});
    const double angle = 80.0 * std::numbers::pi / 180.0;
    const Ray ray{{-std::sin(angle), std::cos(angle), 0}, {std::sin(angle), -std::cos(angle), 0}};
    const double reflected = fresnel_reflectance(std::cos(angle), 1.0 / 1.5);
    CHECK_NEAR(reflected, 0.388, 0.0005);
    check_mean(estimate(PathIntegrator{5}, scene, ray), {reflected, reflected, reflected});
}

TEST_CASE("path: light inside glass that meets the surface at a flat angle stays inside")
{
    // The same pane seen from below, 60 degrees from straight up. That is past the
    // critical angle of 41.8 degrees, so every path is reflected and sees what is below.
    Scene scene;
    scene.background = {0.2, 0.4, 0.6};
    scene.add_object(std::make_unique<Quad>(Transform::rotate_x(-90)),
                     Material{.transparency = 1.0, .ior = 1.5});
    scene.add_area_light(
        Transform::translate({0, 10, 0}) * Transform::rotate_x(90) * Transform::scale(1000.0),
        {1, 1, 1});
    const double angle = 60.0 * std::numbers::pi / 180.0;
    const Ray ray{{-std::sin(angle), -std::cos(angle), 0}, {std::sin(angle), std::cos(angle), 0}};
    const Estimate seen = estimate(PathIntegrator{5}, scene, ray, 2000);
    check_mean(seen, {0.2, 0.4, 0.6});
    CHECK_NEAR(seen.deviation.r, 0.0, 1e-6);
}

TEST_CASE("path: glass dims the light that goes through it by its colour")
{
    // The glass leaves half of the red and a quarter of the blue after one unit. With an
    // index of 1 it neither bends nor reflects light, so a path goes straight through
    // the two units of the ball.
    Scene scene;
    scene.background = {1, 1, 1};
    scene.add_object(std::make_unique<Sphere>(Vec3{0, 0, -3}, 1.0),
                     Material{.color = {0.5, 1.0, 0.25}, .transparency = 1.0, .ior = 1.0});
    const Color seen = test::seen(PathIntegrator{5}, scene, forward);
    CHECK_NEAR(seen.r, 0.25, 1e-6);
    CHECK_NEAR(seen.g, 1.0, 1e-6);
    CHECK_NEAR(seen.b, 0.0625, 1e-6);
}

TEST_CASE("path: each bounce in a closed room adds its share of the light")
{
    // Every wall gives off light and scatters the light of the others. What a wall sends
    // out after no bounce is its own light, emission. Each bounce brings the light of one
    // more round, albedo times the last. So after so many bounces it is
    //   emission * (1 + albedo + albedo^2 + ... + albedo^bounces).
    const Color emission{1.0, 2.0, 0.5};
    const Color albedo{0.6, 0.4, 0.2};
    const Scene scene =
        closed_room(Material{.color = albedo, .diffuse = 1.0, .emission = emission});
    for (const int bounces : {0, 1, 2, 5, 20}) {
        const Color expected{emission.r * geometric_sum(albedo.r, bounces),
                             emission.g * geometric_sum(albedo.g, bounces),
                             emission.b * geometric_sum(albedo.b, bounces)};
        for (const PathStrategy strategy : both_strategies) {
            check_mean(estimate(PathIntegrator{bounces, strategy}, scene, forward), expected);
        }
    }

    // Without a bounce there is nothing to estimate.
    CHECK_COLOR(test::seen(PathIntegrator{0}, scene, forward), 1.0, 2.0, 0.5);
}

TEST_CASE("path: chance ends the paths that the depth does not")
{
    // With no end to the bounces, the light in the closed room adds up to
    //   emission * (1 + albedo + albedo^2 + ...) = emission / (1 - albedo).
    // A million bounces are as good as no end. No path gets that far: after a few
    // bounces each one ends by chance sooner or later, and the others make up for it.
    const Scene scene = closed_room(
        Material{.color = {0.6, 0.4, 0.2}, .diffuse = 1.0, .emission = {1.0, 2.0, 0.5}});
    for (const PathStrategy strategy : both_strategies) {
        check_mean(estimate(PathIntegrator{1000000, strategy}, scene, forward),
                   {1.0 / 0.4, 2.0 / 0.6, 0.5 / 0.8});
    }
}

TEST_CASE("path: a hole lets its share of the paths through")
{
    // A red lamp that is there for a quarter, in front of a blue background. Going
    // through a hole is not a bounce.
    Scene scene;
    scene.background = {0, 0, 2};
    scene.add_object(
        std::make_unique<Quad>(Transform::translate({0, 0, -1})),
        Material{.diffuse = 0.0,
                 .emission = {4, 0, 0},
                 .alpha_map = std::make_shared<CheckerTexture>(Color{0.25, 0, 0}, Color{}, 1, 1)});
    for (const int depth : {0, 5}) {
        const Estimate seen = estimate(PathIntegrator{depth}, scene, forward);
        check_mean(seen, {1.0, 0.0, 1.5});

        // A path sees the lamp or the background, and not a mix of them.
        CHECK_NEAR(seen.deviation.r, 4.0 * std::sqrt(0.25 * 0.75), 0.02);
    }
}

TEST_CASE("path: light that a normal map sends into the surface is lost")
{
    // The map tilts the normal of a floor by 60 degrees, so some of the directions around
    // it go below the floor. Of the light that a level floor would scatter, the share
    // that is left is (1 + cos 60) / 2 = 3/4: seen along the tilted normal, the
    // directions above the floor are half a disk and half of an ellipse that is cos 60
    // wide.
    const Vec3 tilted{std::sin(std::numbers::pi / 3.0), 0.0, 0.5};
    const Color as_color{0.5 * (tilted.x + 1.0), 0.5 * (tilted.y + 1.0), 0.5 * (tilted.z + 1.0)};
    Scene scene;
    scene.background = {1, 1, 1};
    scene.add_object(
        std::make_unique<Quad>(Transform::rotate_x(-90)),
        Material{.diffuse = 0.8,
                 .normal_map = std::make_shared<CheckerTexture>(as_color, Color{}, 1, 1)});
    const Ray down{{0, 1, 0}, {0, -1, 0}};
    for (const PathStrategy strategy : both_strategies) {
        check_mean(estimate(PathIntegrator{5, strategy}, scene, down), {0.6, 0.6, 0.6});
    }
}

TEST_CASE("path: the random numbers decide the path")
{
    const Scene scene = closed_room(Material{.diffuse = 0.5, .emission = {1, 1, 1}});
    const PathIntegrator integrator(5, PathStrategy::uniform);
    const auto seen_with = [&](std::uint64_t seed) {
        Sampler sampler(SamplePattern::grid, seed);
        return integrator.radiance(scene, forward, sampler).r;
    };
    CHECK(seen_with(7) == seen_with(7));
    CHECK(seen_with(7) != seen_with(8));
}

TEST_CASE("path: each strategy has a name")
{
    CHECK(parse_path_strategy("uniform") == PathStrategy::uniform);
    CHECK(parse_path_strategy("cosine") == PathStrategy::cosine);
    CHECK_THROWS_AS(parse_path_strategy("Cosine"), std::invalid_argument);
    CHECK(path_strategy_names().size() == 2);
    for (const std::string_view name : path_strategy_names()) {
        static_cast<void>(parse_path_strategy(name));
    }
}

TEST_CASE("path: the options set the depth and the strategy")
{
    const Scene scene = closed_room(Material{.diffuse = 0.5, .emission = {1, 1, 1}});
    CHECK_COLOR(test::seen(*make_integrator("path", {.max_depth = 0}), scene, forward), 1, 1, 1);

    // The same path as when the depth is given directly.
    const Color two_bounces = test::seen(PathIntegrator{2}, scene, forward);
    CHECK(two_bounces.r > 1.0);
    CHECK_COLOR(test::seen(*make_integrator("path", {.max_depth = 2}), scene, forward),
                two_bounces.r, two_bounces.g, two_bounces.b);

    // The strategy is cosine unless the options say otherwise.
    const Color even = test::seen(PathIntegrator{2, PathStrategy::uniform}, scene, forward);
    CHECK(even.r != two_bounces.r);
    CHECK_COLOR(test::seen(*make_integrator("path", {.max_depth = 2,
                                                     .path_strategy = PathStrategy::uniform}),
                           scene, forward),
                even.r, even.g, even.b);
    CHECK_COLOR(test::seen(PathIntegrator{2, PathStrategy::cosine}, scene, forward),
                two_bounces.r, two_bounces.g, two_bounces.b);

    CHECK_THROWS_AS(PathIntegrator{-1}, std::invalid_argument);
    CHECK_THROWS_AS(make_integrator("path", {.max_depth = -1}), std::invalid_argument);
}
