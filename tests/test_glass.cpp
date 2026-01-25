#include "support.h"

#include "core/optics.h"
#include "render/integrator.h"
#include "scene/shape.h"

#include <cmath>
#include <memory>

using namespace lt;

namespace {

const Ray forward{{0, 0, 0}, {0, 0, -1}};

// A clear ball at z = -3. Its own colour, black, shows only at the depth limit.
Scene clear_ball(double ior)
{
    Scene scene;
    scene.add_object(std::make_unique<Sphere>(Vec3{0, 0, -3}, 1.0),
              Material{.ambient = 0.0, .transparency = 1.0, .ior = ior});
    return scene;
}

}  // namespace

TEST_CASE("glass: a surface is in part itself, in part a mirror and in part a window")
{
    // The surface is a quarter white, a quarter mirror and half glass, and glass
    // reflects 4 in 100 of the light that meets it head on: 0.27 is reflected and
    // 0.48 gets past. A red square is behind the ball, and all around is blue.
    Scene scene;
    scene.background = {0, 0, 1};
    scene.add_object(std::make_unique<Sphere>(Vec3{0, 0, -3}, 1.0),
              Material{.reflectivity = 0.25, .transparency = 0.5});
    scene.add_object(std::make_unique<Quad>(Transform::translate({0, 0, -6})),
              Material{.color = {1, 0, 0}});

    // The ball's far side, seen from inside, reflects the white of its near side.
    const double white = 0.25 + 0.48 * (0.25 + 0.27);
    CHECK_COLOR(test::seen(WhittedIntegrator{2}, scene, forward), white + 0.48 * 0.48, white,
                white + 0.27);

    // With one surface fewer, all that shows of the far side is its own colour.
    CHECK_COLOR(test::seen(WhittedIntegrator{1}, scene, forward), 0.73, 0.73, 1.0);
    CHECK_COLOR(test::seen(WhittedIntegrator{0}, scene, forward), 1, 1, 1);
}

TEST_CASE("glass: a clear ball cannot be seen when all around it looks the same")
{
    // Whatever is not reflected gets past, so no light is lost.
    for (const double ior : {1.0, 1.5, 2.4}) {
        Scene scene = clear_ball(ior);
        scene.background = {1.0, 0.5, 0.25};
        for (double offset = 0.0; offset < 0.95; offset += 0.1) {
            const Ray ray{{offset, 0, 0}, {0, 0, -1}};
            const Color seen = test::seen(WhittedIntegrator{20}, scene, ray);
            CHECK_NEAR(seen.r, 1.0, 1e-6);
            CHECK_NEAR(seen.g, 0.5, 1e-6);
            CHECK_NEAR(seen.b, 0.25, 1e-6);
        }
    }
}

TEST_CASE("glass: a ball bends light toward its focus")
{
    // Light that runs close to the axis of a ball of radius r crosses the axis
    // n r / (2 (n - 1)) behind its centre. That is 1.5 for glass, where a tiny
    // green ball waits.
    const auto green_seen = [](double ior, Vec3 from) {
        Scene scene = clear_ball(ior);
        scene.add_object(std::make_unique<Sphere>(Vec3{0, 0, -4.5}, 0.003),
                         Material{.color = {0, 1, 0}});
        return test::seen(WhittedIntegrator{2}, scene, {from, {0, 0, -1}}).g;
    };
    for (const Vec3 from : {Vec3{0.05, 0, 0}, Vec3{-0.05, 0, 0}, Vec3{0, 0.05, 0}}) {
        CHECK_NEAR(green_seen(1.5, from), 0.96 * 0.96, 1e-3);
        CHECK_NEAR(green_seen(1.3, from), 0.0, 0.0);
        CHECK_NEAR(green_seen(1.8, from), 0.0, 0.0);
        CHECK_NEAR(green_seen(1.0, from), 0.0, 0.0);
    }
}

TEST_CASE("glass: light inside glass meets its surface from the other side")
{
    // Inside a wide cylinder of glass that is white on the inside, looking at the
    // top from below. All around is red.
    Scene scene;
    scene.background = {1, 0, 0};
    scene.add_object(std::make_unique<Cylinder>(Transform::scale({10, 1, 10})),
              Material{.transparency = 1.0});
    const auto seen_at = [&](double sine) {
        const Vec3 direction{sine, std::sqrt(1.0 - sine * sine), 0.0};
        return test::seen(WhittedIntegrator{1}, scene, {{0, 0, 0}, direction});
    };

    // At 30 degrees some of the light gets out. Straight up, most of it does.
    const double reflected = fresnel_reflectance(std::sqrt(0.75), 1.5);
    CHECK_COLOR(seen_at(0.5), 1, reflected, reflected);
    CHECK_COLOR(seen_at(0.0), 1, 0.04, 0.04);

    // Past 41.8 degrees, where the sine is 2 / 3, none does.
    CHECK_COLOR(seen_at(0.67), 1, 1, 1);
    CHECK_COLOR(seen_at(0.9), 1, 1, 1);
}

TEST_CASE("glass: the longer light goes through coloured glass, the more colour it takes")
{
    // After each unit of glass half the red and nine tenths of the green are left.
    const auto left = [](double thickness) {
        return Color{std::pow(0.5, thickness), std::pow(0.9, thickness), 1.0};
    };

    Scene scene;
    scene.background = {1, 1, 1};
    scene.add_object(std::make_unique<Sphere>(Vec3{0, 0, -3}, 2.0),
              Material{.color = {0.5, 0.9, 1.0}, .ambient = 0.0, .transparency = 1.0});

    // A ray that passes a ball's centre at a distance d goes 2 sqrt(r^2 - (d / n)^2)
    // through the glass. Its first reflection stays white.
    for (const double distance : {0.0, 0.5, 1.0, 1.5, 1.9}) {
        const double sine = distance / 2.0;
        const double reflected = fresnel_reflectance(std::sqrt(1.0 - sine * sine), 1.0 / 1.5);
        const double passed = (1.0 - reflected) * (1.0 - reflected);
        const Color color = left(2.0 * std::sqrt(4.0 - std::pow(distance / 1.5, 2.0)));
        const Color seen = test::seen(WhittedIntegrator{2}, scene, {{distance, 0, 5}, {0, 0, -1}});
        CHECK_NEAR(seen.r, reflected + passed * color.r, 1e-8);
        CHECK_NEAR(seen.g, reflected + passed * color.g, 1e-8);
        CHECK_NEAR(seen.b, reflected + passed * color.b, 1e-8);
    }

    // A ray that starts inside, half a unit from the surface.
    const Color inside = test::seen(WhittedIntegrator{1}, scene, {{0, 0, -4.5}, {0, 0, -1}});
    CHECK_COLOR(inside, 0.96 * left(0.5).r, 0.96 * left(0.5).g, 0.96);
}

TEST_CASE("glass: the colour of a surface that is not glass is on its outside alone")
{
    // Inside a ball that is half a mirror.
    Scene scene;
    scene.add_object(std::make_unique<Sphere>(Vec3{0, 0, 0}, 1.0),
              Material{.color = {0.5, 0.9, 1.0}, .reflectivity = 0.5});
    CHECK_COLOR(test::seen(WhittedIntegrator{3}, scene, forward), 0.5, 0.9, 1.0);
}
