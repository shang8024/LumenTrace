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
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>

using namespace lt;

namespace {

const Ray forward{{0, 0, 0}, {0, 0, -1}};

// What many paths along one ray see.
struct Estimate {
    Color mean;
    Color deviation;  // How far one path is from the mean: the standard deviation.
    int paths = 0;
};

// Adds up colours for their mean and their deviation.
class Tally {
public:
    void add(Color seen)
    {
        REQUIRE(is_finite(seen) && seen.r >= 0.0 && seen.g >= 0.0 && seen.b >= 0.0);
        sum_ += seen;
        sum_of_squares_ += seen * seen;
        ++count_;
    }

    Estimate result() const
    {
        const Color mean = sum_ * (1.0 / count_);
        const Color variance = sum_of_squares_ * (1.0 / count_) - mean * mean;
        const auto root = [](double value) { return std::sqrt(std::max(0.0, value)); };
        return {mean, {root(variance.r), root(variance.g), root(variance.b)}, count_};
    }

private:
    Color sum_;
    Color sum_of_squares_;
    int count_ = 0;
};

// Each path has random numbers of its own, and the seed is fixed. So a check of an
// estimate passes always or never.
Estimate estimate(const Integrator& integrator, const Scene& scene, const Ray& ray,
                  int paths = 40000)
{
    Sampler sampler(SamplePattern::random, 1);
    Tally tally;
    for (int i = 0; i < paths; ++i) {
        tally.add(integrator.radiance(scene, ray, sampler));
    }
    return tally.result();
}

// What whole pixels see along one ray: each pixel is the mean of side * side paths, which
// get their numbers under a pattern, and has a seed of its own. The estimate is of such
// means, so its deviation says how far one pixel is from the truth.
Estimate estimate_pixels(const Integrator& integrator, const Scene& scene, const Ray& ray,
                         SamplePattern pattern, int side, int pixels = 500)
{
    Tally tally;
    for (int pixel = 0; pixel < pixels; ++pixel) {
        Sampler sampler(pattern, static_cast<std::uint64_t>(pixel) + 1);
        Color total;
        sampler.sample_unit_square(
            side, [&](double, double) { total += integrator.radiance(scene, ray, sampler); });
        tally.add(total * (1.0 / (side * side)));
    }
    return tally.result();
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

// Two estimates of the same thing differ by no more than chance allows: by four times the
// standard error of their difference.
void check_same_mean(const Estimate& one, const Estimate& other)
{
    const auto margin = [&](double first, double second) {
        return 4.0 * std::sqrt(first * first / one.paths + second * second / other.paths) + 1e-9;
    };
    CHECK_NEAR(one.mean.r, other.mean.r, margin(one.deviation.r, other.deviation.r));
    CHECK_NEAR(one.mean.g, other.mean.g, margin(one.deviation.g, other.deviation.g));
    CHECK_NEAR(one.mean.b, other.mean.b, margin(one.deviation.b, other.deviation.b));
}

const PathStrategy every_strategy[] = {PathStrategy::uniform, PathStrategy::cosine,
                                       PathStrategy::lights, PathStrategy::mis};

// All but PathStrategy::lights. A path that only aims at a lamp brings back the more the
// nearer the lamp is, without limit. In the closed room, where a lamp is as near as one
// wall is to the next in a corner, the mean of many such paths settles too slowly to be
// within four standard errors every time. With mis a near lamp counts for little where a
// surface aims at it, so there is a limit again.
const PathStrategy steady_strategies[] = {PathStrategy::uniform, PathStrategy::cosine,
                                          PathStrategy::mis};

// 1 + ratio + ratio^2 + ... + ratio^last.
double geometric_sum(double ratio, int last)
{
    return (1.0 - std::pow(ratio, last + 1)) / (1.0 - ratio);
}

// A level floor through the origin, from -1 to 1 each way. Its upper side is the front.
Scene scene_with_floor(const Material& floor)
{
    Scene scene;
    scene.add_object(std::make_unique<Quad>(Transform::rotate_x(-90)), floor);
    return scene;
}

// A floor that scatters 0.8 of the red light, 0.4 of the green and 0.2 of the blue.
const Material floor_material{.color = {1.0, 0.5, 0.25}, .diffuse = 0.8};
const Color floor_albedo{0.8, 0.4, 0.2};

// The viewer looks at the middle of the floor, from straight above and from far to the
// side, where no lamp over the floor is in the way.
const Ray from_above{{0, 1, 0}, {0, -1, 0}};
const Ray from_the_side{{-3, 0.5, 0}, normalized(Vec3{3, -0.5, 0})};

// The direction at an angle to the floor's normal, leaning toward +x.
Vec3 leaning(double degrees)
{
    const double angle = degrees * std::numbers::pi / 180.0;
    return {std::sin(angle), std::cos(angle), 0.0};
}

// The square of Quad as a shape that cannot say where its surface is. So nothing can aim
// at it.
class PlainSquare final : public Shape {
public:
    using Shape::Shape;

protected:
    std::optional<Crossing> find_local_crossing(const Ray& ray, double t_min,
                                                double t_max) const override
    {
        const double t = -ray.origin.z / ray.direction.z;
        const Vec3 point = ray.at(t);
        const bool inside = std::abs(point.x) <= 1.0 && std::abs(point.y) <= 1.0;
        return t > t_min && t < t_max && inside ? std::optional{Crossing{.t = t}} : std::nullopt;
    }

    LocalSurface local_surface_at(Vec3 point, int) const override
    {
        return {.geometric_normal = {0, 0, 1},
                .uv = {0.5 * (point.x + 1.0), 0.5 * (point.y + 1.0)},
                .tangent_u = {1, 0, 0},
                .tangent_v = {0, 1, 0}};
    }

    double local_reach(Vec3 direction) const override
    {
        return std::abs(direction.x) + std::abs(direction.y);
    }
};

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
        for (const PathStrategy strategy : every_strategy) {
            const PathIntegrator integrator(depth, strategy);
            CHECK_COLOR(test::seen(integrator, scene, forward), 3, 2, 1);
            CHECK_COLOR(test::seen(integrator, scene, from_behind), 0, 0, 0);
        }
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
    for (const PathStrategy strategy : every_strategy) {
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
        for (const PathStrategy strategy : every_strategy) {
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
        for (const PathStrategy strategy : every_strategy) {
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
        for (const PathStrategy strategy : every_strategy) {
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
    for (const PathStrategy strategy : every_strategy) {
        CHECK_COLOR(test::seen(PathIntegrator{1, strategy}, scene, forward), 3, 2, 1);
    }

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
        for (const PathStrategy strategy : steady_strategies) {
            check_mean(estimate(PathIntegrator{bounces, strategy}, scene, forward), expected);
        }
    }

    // A path that only aims at the walls does so from the middle of a wall on its first
    // bounce, where no other wall is near.
    check_mean(estimate(PathIntegrator{1, PathStrategy::lights}, scene, forward),
               emission * (Color{1.0, 1.0, 1.0} + albedo));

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
    for (const PathStrategy strategy : steady_strategies) {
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
    for (const PathStrategy strategy : every_strategy) {
        check_mean(estimate(PathIntegrator{5, strategy}, scene, down), {0.6, 0.6, 0.6});
    }
}

TEST_CASE("path: a point light lights a surface less the farther away it is")
{
    // A point has no size, so no path can run into one. Every surface that a path bounces
    // off looks for the point lights instead. The intensity is the light's power for each
    // unit of solid angle. From a distance d, at an angle t to the normal, a surface that
    // scatters light evenly sends back
    //   albedo / pi * intensity * cos t / d^2.
    // Nothing of this is left to chance, so every path brings the same.
    const Color intensity{5.0, 10.0, 20.0};
    for (const double degrees : {0.0, 60.0}) {
        for (const double distance : {0.5, 3.0}) {
            Scene scene = scene_with_floor(floor_material);
            scene.point_lights.push_back({leaning(degrees) * distance, intensity});
            const Color expected =
                floor_albedo * intensity *
                (leaning(degrees).y / (std::numbers::pi * distance * distance));
            for (const PathStrategy strategy : every_strategy) {
                const Estimate seen =
                    estimate(PathIntegrator{5, strategy}, scene, from_above, 200);
                check_mean(seen, expected);
                CHECK_NEAR(seen.deviation.r, 0.0, 1e-6);
            }

            // Light that comes by way of a surface has made a bounce.
            CHECK_COLOR(test::seen(PathIntegrator{0}, scene, from_above), 0, 0, 0);
        }
    }

    // A light under the floor does not reach the side that the viewer sees.
    Scene scene = scene_with_floor(floor_material);
    scene.point_lights.push_back({{0.5, -1, 0}, intensity});
    for (const PathStrategy strategy : every_strategy) {
        CHECK_COLOR(test::seen(PathIntegrator{5, strategy}, scene, from_above), 0, 0, 0);
    }
}

TEST_CASE("path: a point light shows in a highlight")
{
    // The viewer looks straight down, so the mirror direction is the normal. A point light
    // at an angle a to it, 2 away, comes back as
    //   (albedo + specular * cos^shininess a) / pi * intensity * cos a / 2^2,
    // of which the second part is the highlight. It is brightest when the light is where
    // a mirror would show it.
    for (const double degrees : {0.0, 30.0}) {
        Scene scene =
            scene_with_floor(Material{.diffuse = 0.5, .specular = 0.6, .shininess = 10.0});
        scene.point_lights.push_back({leaning(degrees) * 2.0, {4, 8, 16}});
        const double cosine = leaning(degrees).y;
        const double share = (0.5 + 0.6 * std::pow(cosine, 10.0)) / std::numbers::pi * cosine;
        for (const PathStrategy strategy : every_strategy) {
            const Estimate seen = estimate(PathIntegrator{5, strategy}, scene, from_above, 200);
            check_mean(seen, {share, 2.0 * share, 4.0 * share});
            CHECK_NEAR(seen.deviation.r, 0.0, 1e-6);
        }
    }
}

TEST_CASE("path: each of several point lights counts")
{
    // A red light straight above a white floor, and a blue one twice as far away and four
    // times as strong. Each alone makes the floor 1 bright. A path looks for one of them,
    // which chance picks, and counts it twice to stand for the other too.
    const double pi = std::numbers::pi;
    Scene scene = scene_with_floor(Material{.diffuse = 1.0});
    scene.point_lights.push_back({{0, 1, 0}, {pi, 0, 0}});
    scene.point_lights.push_back({{0, 2, 0}, {0, 0, 4.0 * pi}});
    for (const PathStrategy strategy : every_strategy) {
        const Estimate seen = estimate(PathIntegrator{5, strategy}, scene, from_above);
        check_mean(seen, {1.0, 0.0, 1.0});
        CHECK_NEAR(seen.deviation.r, 1.0, 0.01);
        CHECK_NEAR(seen.deviation.b, 1.0, 0.01);
    }
}

TEST_CASE("path: a surface aims more often at the lamps that make it bright")
{
    // Eleven lamps over a white floor. One of them makes it 0.9 bright, and each of the
    // others 0.01. A path looks for one lamp only. If it picked any of them as often, it
    // would see 11 * 0.9 once in eleven times and next to nothing otherwise, so paths would
    // be 2.8 apart. When it picks each as often as it counts, every path sees 1. One pick in
    // ten is of any lamp, which leaves paths 0.21 apart.
    const double pi = std::numbers::pi;
    const auto lamp_place = [](int i) {
        return leaning(12.0 * i - 60.0) * (i == 4 ? 0.7 : 1.0 + 0.3 * i);
    };
    const auto brightness = [](int i) { return i == 4 ? 0.9 : 0.01; };

    // A point light makes the floor as bright as its intensity / pi * cos t / d^2.
    Scene points = scene_with_floor(Material{.diffuse = 1.0});
    for (int i = 0; i <= 10; ++i) {
        const Vec3 place = lamp_place(i);
        const double squared = dot(place, place);
        const double intensity = brightness(i) * pi * squared * std::sqrt(squared) / place.y;
        points.point_lights.push_back({place, {intensity, intensity, intensity}});
    }
    for (const PathStrategy strategy : every_strategy) {
        const Estimate seen = estimate(PathIntegrator{5, strategy}, points, from_above);
        check_mean(seen, {1, 1, 1});
        CHECK_NEAR(seen.deviation.r, 0.21, 0.01);
    }

    // A ball of radius r makes it as bright as its emission * cos t * (r / d)^2. A point on it
    // that a path aims at can be on its far side, so paths are farther apart.
    Scene balls = scene_with_floor(Material{.diffuse = 1.0});
    for (int i = 0; i <= 10; ++i) {
        const Vec3 place = lamp_place(i);
        const double emission =
            brightness(i) * dot(place, place) * length(place) / (place.y * 0.01 * 0.01);
        balls.add_object(std::make_unique<Sphere>(place, 0.01),
                         Material{.emission = {emission, emission, emission}});
    }
    for (const PathStrategy strategy : {PathStrategy::lights, PathStrategy::mis}) {
        const Estimate seen = estimate(PathIntegrator{1, strategy}, balls, from_above);
        check_mean(seen, {1, 1, 1});
        CHECK(seen.deviation.r < 1.5);
    }

    // Lamps under the floor have no chance but the one pick in ten. The one lamp over it makes
    // it 1 bright. Without the others every path would see that.
    Scene hidden = scene_with_floor(Material{.diffuse = 1.0});
    for (int i = 0; i < 10; ++i) {
        hidden.point_lights.push_back({leaning(12.0 * i - 60.0) * -0.5, {50, 50, 50}});
    }
    hidden.point_lights.push_back({{0, 1, 0}, {pi, pi, pi}});
    for (const PathStrategy strategy : every_strategy) {
        const Estimate seen = estimate(PathIntegrator{5, strategy}, hidden, from_above);
        check_mean(seen, {1, 1, 1});
        CHECK(seen.deviation.r < 0.35);
    }
}

TEST_CASE("path: a lamp counts as much however seldom it is picked")
{
    // Lamps over a floor that a path has reason to overlook. One is a checkerboard that seems
    // to be all black, as its white squares lie between the points where the scene looks at
    // it. One is a ball that is nearly all under the floor. And a bright point light is behind
    // a screen. No formula says how bright the floor is, but paths that aim at the lamps and
    // paths that find them by chance must agree on it.
    Scene scene = scene_with_floor(floor_material);
    scene.add_object(
        std::make_unique<Quad>(Transform::translate({-1, 1, 0}) * Transform::rotate_x(90) *
                               Transform::scale(0.7)),
        Material{.emission = {3, 3, 3},
                 .texture = std::make_shared<CheckerTexture>(Color{}, Color{1, 1, 1}, 32, 32)});
    REQUIRE(scene.lamps().size() == 1);
    CHECK_COLOR(scene.lamps()[0].intensity, 0, 0, 0);
    scene.add_object(std::make_unique<Sphere>(Vec3{1.5, -0.6, 0}, 0.9),
                     Material{.emission = {8, 8, 8}});
    scene.point_lights.push_back({{0, 1, 0.5}, {90, 90, 90}});
    scene.add_object(std::make_unique<Quad>(Transform::translate({0, 0.8, 0.4}) *
                                            Transform::rotate_x(90) * Transform::scale(0.3)));

    const Estimate found =
        estimate(PathIntegrator{1, PathStrategy::cosine}, scene, from_the_side);
    const Estimate aimed =
        estimate(PathIntegrator{1, PathStrategy::lights}, scene, from_the_side);
    const Estimate shared = estimate(PathIntegrator{1, PathStrategy::mis}, scene, from_the_side);
    CHECK(found.mean.r > 0.1);
    check_same_mean(found, aimed);
    check_same_mean(found, shared);
}

TEST_CASE("path: what is between a surface and a lamp shades the surface")
{
    // A square halfway between a white floor and a lamp 2 above it. The viewer looks past
    // the square from the side.
    const double pi = std::numbers::pi;
    const Ray past{{-2, 2, 0}, normalized(Vec3{1, -1, 0})};
    const auto screened_by = [](const Material& screen) {
        Scene scene = scene_with_floor(Material{.diffuse = 1.0});
        scene.add_object(std::make_unique<Quad>(Transform::translate({0, 1, 0}) *
                                                Transform::rotate_x(-90) * Transform::scale(0.5)),
                         screen);
        return scene;
    };
    const Material opaque{};
    const Material quarter{
        .alpha_map = std::make_shared<CheckerTexture>(Color{0.25, 0, 0}, Color{}, 1, 1)};

    for (const PathStrategy strategy : every_strategy) {
        const PathIntegrator integrator(5, strategy);

        // A point light there makes the floor 1 bright. A screen that lets nothing
        // through leaves it dark, and one that is there for a quarter lets 3/4 of the
        // light past. The shadow ray counts that share, so every path brings the same.
        for (const bool holes : {false, true}) {
            Scene scene = screened_by(holes ? quarter : opaque);
            scene.point_lights.push_back({{0, 2, 0}, {4.0 * pi, 4.0 * pi, 4.0 * pi}});
            const Estimate seen = estimate(integrator, scene, past, 200);
            const double expected = holes ? 0.75 : 0.0;
            check_mean(seen, {expected, expected, expected});
            CHECK_NEAR(seen.deviation.r, 0.0, 1e-6);
        }

        // A ball of radius 0.2 for a lamp is a cone of directions with sin a = 0.1, and
        // 0.01 of its light comes back from the floor. A path that runs into the screen
        // on its way to the lamp gets through three times out of four.
        for (const bool holes : {false, true}) {
            Scene scene = screened_by(holes ? quarter : opaque);
            scene.add_object(std::make_unique<Sphere>(Vec3{0, 2, 0}, 0.2),
                             Material{.emission = {100, 200, 400}});
            const double share = holes ? 0.75 : 0.0;
            check_mean(estimate(integrator, scene, past), {share, 2.0 * share, 4.0 * share});
        }
    }
}

TEST_CASE("path: a lamp lights a surface with its front only")
{
    // A square lamp of side 2, level, one unit above the floor. For the point below its
    // middle it takes up
    //   4 / pi * atan(1 / sqrt(2)) / sqrt(2) = 0.554
    // of the directions above the floor, when each counts by its cosine. So that share of
    // the lamp's light, times the albedo, comes back if the lamp faces the floor.
    const double share = 4.0 / std::numbers::pi * std::atan(std::sqrt(0.5)) * std::sqrt(0.5);
    CHECK_NEAR(share, 0.554, 0.0005);
    const Color emission{3.0, 2.0, 1.0};
    for (const PathStrategy strategy : every_strategy) {
        const PathIntegrator integrator(5, strategy);
        Scene lit = scene_with_floor(floor_material);
        lit.add_area_light(Transform::translate({0, 1, 0}) * Transform::rotate_x(90), emission);
        check_mean(estimate(integrator, lit, from_the_side), floor_albedo * emission * share);

        // Turned over, it shows the floor its back.
        Scene unlit = scene_with_floor(floor_material);
        unlit.add_area_light(Transform::translate({0, 1, 0}) * Transform::rotate_x(-90),
                             emission);
        check_mean(estimate(integrator, unlit, from_the_side, 2000), {});
    }
}

TEST_CASE("path: a path that aims at a small lamp need not find it by chance")
{
    // A ball of radius 0.5 whose centre is 5 away is a cone of directions with
    // sin a = 0.1. When the cone is at an angle t to the normal, the floor sends back
    // albedo * sin^2 a * cos t of the lamp's light. One path in a hundred runs into the
    // lamp by chance. A path that aims at it sees it whenever the point it aims at is on
    // the near side.
    const Color emission{100.0, 200.0, 400.0};
    for (const double degrees : {0.0, 45.0}) {
        Scene scene = scene_with_floor(floor_material);
        scene.add_object(std::make_unique<Sphere>(leaning(degrees) * 5.0, 0.5),
                         Material{.emission = emission});
        const Color expected = floor_albedo * emission * (0.01 * leaning(degrees).y);
        const Estimate found = estimate(PathIntegrator{5, PathStrategy::cosine}, scene, from_above);
        const Estimate aimed = estimate(PathIntegrator{5, PathStrategy::lights}, scene, from_above);
        check_mean(found, expected);
        check_mean(aimed, expected);
        CHECK(aimed.deviation.r < 0.2 * found.deviation.r);
    }
}

TEST_CASE("path: a lamp of any shape lights a surface by what it takes up of the view")
{
    // What a lamp sends to a point depends on its outline as seen from there, and not on
    // its shape. Seen along its axis, a stretched ball and a can both have a round
    // outline, a cone of directions of some half angle a, and a floor straight below
    // sends back albedo * sin^2 a of the lamp's light.
    //   A ball of radius 1, stretched to 3 along the axis, with its centre 5 away:
    //     sin^2 a = 1 / (1 + 5^2 - 3^2) = 1/17.
    //   A can of radius 1 whose near lid is 2 away:
    //     sin^2 a = 1 / (1 + 2^2) = 1/5.
    // The points that a path aims at are closer together on some parts of the stretched
    // ball than on others. On the can they are on the wall and on both lids, of which
    // only the near lid faces the floor.
    const Color emission{3.0, 2.0, 1.0};
    Scene ball = scene_with_floor(floor_material);
    ball.add_object(
        std::make_unique<Sphere>(Transform::translate({0, 5, 0}) * Transform::scale({1, 3, 1})),
        Material{.emission = emission});
    Scene can = scene_with_floor(floor_material);
    can.add_object(
        std::make_unique<Cylinder>(Transform::translate({0, 4, 0}) * Transform::scale({1, 2, 1})),
        Material{.emission = emission});
    for (const PathStrategy strategy : every_strategy) {
        const PathIntegrator integrator(5, strategy);
        check_mean(estimate(integrator, ball, from_above), floor_albedo * emission * (1.0 / 17.0));
        check_mean(estimate(integrator, can, from_above), floor_albedo * emission * 0.2);
    }
}

TEST_CASE("path: a lamp in a mirror or behind glass is found by the path itself")
{
    // A quarter of each wall of the closed room is a mirror. A bounce brings back 1/4 of
    // the light as a mirror does and 3/4 * albedo of it by scattering, so each bounce
    // adds 1/4 + 3/4 * albedo times what the last one added. A wall that scatters the
    // path can aim at the lamps, which are the walls. A wall that mirrors it cannot, and
    // then the light of the wall that the path meets next counts there.
    const Color emission{1.0, 2.0, 0.5};
    const Color albedo{0.6, 0.4, 0.2};
    const Scene room = closed_room(
        Material{.color = albedo, .diffuse = 1.0, .reflectivity = 0.25, .emission = emission});
    for (const int bounces : {1, 2, 5}) {
        const auto sum = [&](double scattered) {
            return geometric_sum(0.25 + 0.75 * scattered, bounces);
        };
        const Color expected{emission.r * sum(albedo.r), emission.g * sum(albedo.g),
                             emission.b * sum(albedo.b)};
        for (const PathStrategy strategy : steady_strategies) {
            check_mean(estimate(PathIntegrator{bounces, strategy}, room, forward), expected);
        }
        if (bounces == 1) {
            check_mean(estimate(PathIntegrator{1, PathStrategy::lights}, room, forward), expected);
        }
    }

    // After more bounces, a room whose walls are dark and a quarter mirror, with a ball
    // for a lamp that hangs clear of them. The lamp counts where a wall aims at it, and
    // where a path runs into it from the viewer or from a mirror. No formula says how
    // bright the wall is, but the ways to find the lamp must agree on it.
    Scene hung = closed_room(Material{.color = albedo, .diffuse = 1.0, .reflectivity = 0.25});
    hung.add_object(std::make_unique<Sphere>(Vec3{0.3, 0.2, 0.1}, 0.2),
                    Material{.emission = {20.0, 20.0, 20.0}});
    const Estimate found = estimate(PathIntegrator{5, PathStrategy::cosine}, hung, forward);
    const Estimate aimed = estimate(PathIntegrator{5, PathStrategy::lights}, hung, forward);
    const Estimate shared = estimate(PathIntegrator{5, PathStrategy::mis}, hung, forward);
    CHECK(found.mean.r > 0.5);
    check_same_mean(found, aimed);
    check_same_mean(found, shared);

    // A lamp inside a ball of glass that neither bends nor reflects light looks as it
    // does without the glass. A shadow ray stops at glass, so aiming at this lamp brings
    // nothing, and all of its light comes with the paths that go through the glass.
    Scene scene = scene_with_floor(floor_material);
    scene.add_object(std::make_unique<Sphere>(Vec3{0, 5, 0}, 0.5),
                     Material{.emission = {100, 200, 400}});
    scene.add_object(std::make_unique<Sphere>(Vec3{0, 5, 0}, 1.0),
                     Material{.transparency = 1.0, .ior = 1.0});
    for (const PathStrategy strategy : every_strategy) {
        check_mean(estimate(PathIntegrator{5, strategy}, scene, from_above),
                   floor_albedo * Color{1.0, 2.0, 4.0});
    }
}

TEST_CASE("path: a lamp that no path can aim at is found by chance")
{
    const PlainSquare plain{Transform{}};
    const std::optional<Hit> hit = plain.intersect({{0, 0, 1}, {0, 0, -1}}, 0.0, 2.0);
    REQUIRE(hit.has_value());
    CHECK(!plain.can_be_sampled());
    CHECK(!plain.sample_surface(0.5, 0.5).has_value());
    CHECK(plain.sample_density(*hit) == 0.0);
    CHECK(Quad{Transform{}}.can_be_sampled());

    // The square lamp over the floor again, as a shape that cannot say where its surface
    // is. It lights the floor as much, whatever the strategy.
    const double share = 4.0 / std::numbers::pi * std::atan(std::sqrt(0.5)) * std::sqrt(0.5);
    const double quarter_pi = 0.25 * std::numbers::pi;
    const Color emission{3.0, 2.0, 1.0};
    for (const PathStrategy strategy : every_strategy) {
        const PathIntegrator integrator(5, strategy);
        Scene scene = scene_with_floor(floor_material);
        scene.add_object(std::make_unique<PlainSquare>(Transform::translate({0, 1, 0}) *
                                                       Transform::rotate_x(90)),
                         Material{.emission = emission});
        check_mean(estimate(integrator, scene, from_the_side), floor_albedo * emission * share);

        // Nor is it one of the lamps that a path chooses from. Here it is turned over,
        // and a point light under it makes a white floor 1 bright. Every path looks for
        // the point light, so all of them bring the same.
        Scene other = scene_with_floor(Material{.diffuse = 1.0});
        other.add_object(std::make_unique<PlainSquare>(Transform::translate({0, 1, 0}) *
                                                       Transform::rotate_x(-90)),
                         Material{.emission = emission});
        other.point_lights.push_back({{0, 0.5, 0}, {quarter_pi, quarter_pi, quarter_pi}});
        const Estimate seen = estimate(integrator, other, from_the_side, 200);
        check_mean(seen, {1.0, 1.0, 1.0});
        CHECK_NEAR(seen.deviation.r, 0.0, 1e-6);
    }
}

TEST_CASE("path: a lamp with a picture or with holes is as bright however a path finds it")
{
    // A lamp of each shape with a pattern of two colours and with holes, tilted and
    // stretched, to one side over the floor. No formula says how bright the floor is,
    // but the paths that run into the lamp and those that aim at it must agree on it.
    const Color orange{1.0, 0.2, 0.1};
    const Color blue{0.1, 0.3, 1.0};
    const Material lamp{
        .emission = {6.0, 6.0, 6.0},
        .texture = std::make_shared<CheckerTexture>(orange, blue, 3, 2),
        .alpha_map = std::make_shared<CheckerTexture>(Color{0.3, 0, 0}, Color{1, 1, 1}, 2, 3)};
    const Transform placement = Transform::translate({0.3, 1.5, -0.2}) * Transform::rotate_z(25) *
                                Transform::rotate_x(70) * Transform::scale({0.9, 0.5, 0.7});
    const auto agree_on = [&](std::unique_ptr<Shape> shape) {
        Scene scene = scene_with_floor(floor_material);
        scene.add_object(std::move(shape), lamp);
        const Estimate found =
            estimate(PathIntegrator{5, PathStrategy::cosine}, scene, from_the_side);
        const Estimate aimed =
            estimate(PathIntegrator{5, PathStrategy::lights}, scene, from_the_side);
        const Estimate shared =
            estimate(PathIntegrator{5, PathStrategy::mis}, scene, from_the_side);
        CHECK(found.mean.r > 0.05);
        check_same_mean(found, aimed);
        check_same_mean(found, shared);
    };
    agree_on(std::make_unique<Quad>(placement));
    agree_on(std::make_unique<Sphere>(placement));
    agree_on(std::make_unique<Cylinder>(placement));
}

TEST_CASE("path: finding a lamp both ways is nearly as good as the better way alone")
{
    // Aiming at a lamp and running into it by chance are each bad somewhere. Where both
    // share the lamp's light, the paths must be far closer to each other than with the
    // worse way alone. They need not be as close as with the better way: where that way
    // alone is nearly exact, the share that the other way has still varies. But what the
    // sharing costs must stay a small part of the light itself.
    const auto check_sharing = [](const Scene& scene, const Ray& ray, Color expected,
                                  PathStrategy better_way, PathStrategy worse_way) {
        const Estimate better = estimate(PathIntegrator{5, better_way}, scene, ray);
        const Estimate worse = estimate(PathIntegrator{5, worse_way}, scene, ray);
        const Estimate shared = estimate(PathIntegrator{5, PathStrategy::mis}, scene, ray);
        check_mean(shared, expected);
        CHECK(better.deviation.r < 0.2 * worse.deviation.r);
        CHECK(shared.deviation.r < 0.2 * worse.deviation.r);
        CHECK(shared.deviation.r < better.deviation.r + 0.3 * expected.r);
    };

    for (const double degrees : {0.0, 45.0}) {
        // A small lamp far away, as in the test of aiming: few paths run into it.
        const Color bright{100.0, 200.0, 400.0};
        Scene small = scene_with_floor(floor_material);
        small.add_object(std::make_unique<Sphere>(leaning(degrees) * 5.0, 0.5),
                         Material{.emission = bright});
        check_sharing(small, from_above, floor_albedo * bright * (0.01 * leaning(degrees).y),
                      PathStrategy::lights, PathStrategy::cosine);

        // A large lamp around the mirror direction, as in the test of highlights, but the
        // highlight is narrow: a shininess of 200. It shows a small part of the lamp, and
        // few of the points that a path aims at are there.
        const double t = degrees * std::numbers::pi / 180.0;
        const Ray ray{{-std::sin(t), std::cos(t), 0}, {std::sin(t), -std::cos(t), 0}};
        const Color soft{2.0, 1.0, 0.5};
        const double from_highlight = 2.0 * 0.6 / 202.0 * (1.0 - std::pow(0.75, 101.0));
        Scene shiny;
        shiny.add_object(std::make_unique<Quad>(Transform::rotate_x(-90)),
                         Material{.specular = 0.6, .shininess = 200.0});
        shiny.add_object(std::make_unique<Sphere>(leaning(degrees) * 5.0, 2.5),
                         Material{.emission = soft});
        check_sharing(shiny, ray, soft * (from_highlight * std::cos(t)), PathStrategy::cosine,
                      PathStrategy::lights);
    }

    // A square lamp of side 2 that is 0.1 above the floor. By the formula in the test of a
    // lamp's front, with c = 10 / sqrt(101), it takes up 4 / pi * c * atan(c) = 0.992 of
    // the view from the point below its middle, so nearly every path runs into it. A path
    // that aims at it brings back hundreds of times more from the point straight above
    // than from a point near a corner.
    const double c = 10.0 / std::sqrt(101.0);
    const double share = 4.0 / std::numbers::pi * c * std::atan(c);
    CHECK_NEAR(share, 0.992, 0.0005);
    const Color emission{3.0, 2.0, 1.0};
    const Ray under_the_lamp{{-3, 0.05, 0}, normalized(Vec3{3, -0.05, 0})};
    Scene close = scene_with_floor(floor_material);
    close.add_area_light(Transform::translate({0, 0.1, 0}) * Transform::rotate_x(90), emission);
    check_sharing(close, under_the_lamp, floor_albedo * emission * share, PathStrategy::cosine,
                  PathStrategy::lights);
}

TEST_CASE("path: Sobol points bring a pixel closer to the truth than random numbers do")
{
    // Under the sobol pattern the 64 paths of a pixel get, at each step, numbers that are
    // spread evenly. The pixels still have the expected mean, and one pixel is far less
    // off: by under a quarter where the light comes straight from a lamp, and by under
    // six tenths where it comes by way of several bounces or of a highlight too.
    const PathIntegrator integrator(5);
    const auto check_pixels = [&](const Scene& scene, const Ray& ray, Color expected,
                                  double less_off) {
        const Estimate by_chance =
            estimate_pixels(integrator, scene, ray, SamplePattern::random, 8);
        const Estimate spread = estimate_pixels(integrator, scene, ray, SamplePattern::sobol, 8);
        check_mean(by_chance, expected);
        check_mean(spread, expected);
        CHECK(spread.deviation.r < less_off * by_chance.deviation.r);
        CHECK(spread.deviation.g < less_off * by_chance.deviation.g);
        CHECK(spread.deviation.b < less_off * by_chance.deviation.b);
    };

    // The square lamp over the floor, as in the test of a lamp's front.
    const Color emission{3.0, 2.0, 1.0};
    const double share = 4.0 / std::numbers::pi * std::atan(std::sqrt(0.5)) * std::sqrt(0.5);
    Scene lit = scene_with_floor(floor_material);
    lit.add_area_light(Transform::translate({0, 1, 0}) * Transform::rotate_x(90), emission);
    check_pixels(lit, from_the_side, floor_albedo * emission * share, 0.25);

    // The closed room, where the light comes by way of up to five bounces.
    const Color glow{1.0, 2.0, 0.5};
    const Color albedo{0.6, 0.4, 0.2};
    const Scene room = closed_room(Material{.color = albedo, .diffuse = 1.0, .emission = glow});
    check_pixels(room, forward,
                 {glow.r * geometric_sum(albedo.r, 5), glow.g * geometric_sum(albedo.g, 5),
                  glow.b * geometric_sum(albedo.b, 5)},
                 0.6);

    // The large lamp over a floor with a highlight, as in the test of highlights.
    const Color soft{2.0, 1.0, 0.5};
    const double from_highlight = 2.0 * 0.6 / 12.0 * (1.0 - std::pow(0.75, 6.0));
    Scene shiny;
    shiny.add_object(std::make_unique<Quad>(Transform::rotate_x(-90)),
                     Material{.diffuse = 0.5, .specular = 0.6, .shininess = 10.0});
    shiny.add_object(std::make_unique<Sphere>(Vec3{0, 5, 0}, 2.5), Material{.emission = soft});
    check_pixels(shiny, from_above, soft * (from_highlight + 0.5 * 0.25), 0.6);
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
    CHECK(parse_path_strategy("lights") == PathStrategy::lights);
    CHECK(parse_path_strategy("mis") == PathStrategy::mis);
    CHECK_THROWS_AS(parse_path_strategy("Cosine"), std::invalid_argument);
    CHECK(path_strategy_names().size() == 4);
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

    // The strategy is mis unless the options say otherwise.
    const Color even = test::seen(PathIntegrator{2, PathStrategy::uniform}, scene, forward);
    CHECK(even.r != two_bounces.r);
    CHECK_COLOR(test::seen(*make_integrator("path", {.max_depth = 2,
                                                     .path_strategy = PathStrategy::uniform}),
                           scene, forward),
                even.r, even.g, even.b);
    CHECK_COLOR(test::seen(PathIntegrator{2, PathStrategy::mis}, scene, forward),
                two_bounces.r, two_bounces.g, two_bounces.b);

    CHECK_THROWS_AS(PathIntegrator{-1}, std::invalid_argument);
    CHECK_THROWS_AS(make_integrator("path", {.max_depth = -1}), std::invalid_argument);
}
