#include "support.h"

#include "geometry/cylinder.h"
#include "geometry/quad.h"
#include "geometry/sphere.h"
#include "math/optics.h"
#include "render/integrator.h"

#include <cmath>
#include <memory>

using namespace lt;

namespace {

const Ray forward{{0, 0, 0}, {0, 0, -1}};

// A clear ball at z = -3. Its own colour, black, shows only at the depth limit.
Scene clear_ball(double ior)
{
    Scene scene;
    scene.add(std::make_unique<Sphere>(Vec3{0, 0, -3}, 1.0),
              Material{.ambient = 0.0, .transparency = 1.0, .ior = ior});
    return scene;
}

}  // namespace

TEST_CASE("glass: a surface is in part itself, in part a mirror and in part a window")
{
    // The surface is a quarter green, a quarter mirror and half glass, and glass
    // reflects 4 in 100 of the light that meets it head on: 0.27 is reflected and
    // 0.48 gets past. A red square is behind the ball, and all around is blue.
    Scene scene;
    scene.background = {0, 0, 1};
    scene.add(std::make_unique<Sphere>(Vec3{0, 0, -3}, 1.0),
              Material{.color = {0, 1, 0}, .reflectivity = 0.25, .transparency = 0.5});
    scene.add(std::make_unique<Quad>(Transform::translate({0, 0, -6})),
              Material{.color = {1, 0, 0}});

    // The ball's far side, seen from inside, reflects the green of its near side.
    const double far_side_green = 0.25 + 0.27;
    CHECK_COLOR(WhittedIntegrator{2}.radiance(scene, forward), 0.48 * 0.48,
                0.25 + 0.48 * far_side_green, 0.27);

    // With one surface fewer, all that shows of the far side is its own colour.
    CHECK_COLOR(WhittedIntegrator{1}.radiance(scene, forward), 0, 0.25 + 0.48, 0.27);
    CHECK_COLOR(WhittedIntegrator{0}.radiance(scene, forward), 0, 1, 0);
}

TEST_CASE("glass: a clear ball cannot be seen when all around it looks the same")
{
    // Whatever is not reflected gets past, so no light is lost.
    for (const double ior : {1.0, 1.5, 2.4}) {
        Scene scene = clear_ball(ior);
        scene.background = {1.0, 0.5, 0.25};
        for (double offset = 0.0; offset < 0.95; offset += 0.1) {
            const Ray ray{{offset, 0, 0}, {0, 0, -1}};
            const Color seen = WhittedIntegrator{20}.radiance(scene, ray);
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
        scene.add(std::make_unique<Sphere>(Vec3{0, 0, -4.5}, 0.003), Material{.color = {0, 1, 0}});
        return WhittedIntegrator{2}.radiance(scene, {from, {0, 0, -1}}).g;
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
    // Inside a wide green cylinder of glass, looking at the top from below. All
    // around is red.
    Scene scene;
    scene.background = {1, 0, 0};
    scene.add(std::make_unique<Cylinder>(Transform::scale({10, 1, 10})),
              Material{.color = {0, 1, 0}, .transparency = 1.0});
    const auto seen_at = [&](double sine) {
        const Vec3 direction{sine, std::sqrt(1.0 - sine * sine), 0.0};
        return WhittedIntegrator{1}.radiance(scene, {{0, 0, 0}, direction});
    };

    // At 30 degrees some of the light gets out. Straight up, most of it does.
    const double reflected = fresnel_reflectance(std::sqrt(0.75), 1.5);
    CHECK_COLOR(seen_at(0.5), 1.0 - reflected, reflected, 0);
    CHECK_COLOR(seen_at(0.0), 0.96, 0.04, 0);

    // Past 41.8 degrees, where the sine is 2 / 3, none does.
    CHECK_COLOR(seen_at(0.67), 0, 1, 0);
    CHECK_COLOR(seen_at(0.9), 0, 1, 0);
}
