#include "support.h"

#include "scene/camera.h"

#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>

using namespace lt;
using test::nearly_equal;

TEST_CASE("camera: the default looks along -z with +x right and +y up")
{
    const Camera camera;
    const Ray center = camera.ray_at(0.0, 0.0);
    CHECK(nearly_equal(center.origin, {0, 0, 0}, 0.0));
    CHECK(nearly_equal(center.direction, {0, 0, -1}, 1e-15));

    // With a 90 degree field of view the image edges are 45 degrees off axis.
    CHECK(nearly_equal(camera.ray_at(1.0, 0.0).direction, normalized({1, 0, -1}), 1e-15));
    CHECK(nearly_equal(camera.ray_at(-1.0, 0.0).direction, normalized({-1, 0, -1}), 1e-15));
    CHECK(nearly_equal(camera.ray_at(0.0, 1.0).direction, normalized({0, 1, -1}), 1e-15));
    CHECK(nearly_equal(camera.ray_at(0.0, -1.0).direction, normalized({0, -1, -1}), 1e-15));
}

TEST_CASE("camera: every ray starts at the camera and has unit length")
{
    const Camera camera({1, 2, 3}, {0.3, -0.2, -1}, {0, 1, 0}, 50.0);
    for (const double x : {-1.0, -0.3, 0.0, 0.8}) {
        for (const double y : {-1.0, 0.1, 1.0}) {
            const Ray ray = camera.ray_at(x, y, 1.5);
            CHECK(nearly_equal(ray.origin, {1, 2, 3}, 0.0));
            CHECK_NEAR(length(ray.direction), 1.0, 1e-15);
        }
    }
}

TEST_CASE("camera: the field of view is the full vertical angle")
{
    const Vec3 forward{0, 0, -1};
    for (const double fov : {30.0, 60.0, 120.0}) {
        const Camera camera({0, 0, 0}, forward, {0, 1, 0}, fov);
        const double half_angle = fov * std::numbers::pi / 360.0;
        CHECK_NEAR(dot(camera.ray_at(0.0, 1.0).direction, forward), std::cos(half_angle), 1e-12);
        CHECK_NEAR(dot(camera.ray_at(0.0, -1.0).direction, forward), std::cos(half_angle), 1e-12);
    }
}

TEST_CASE("camera: the aspect ratio widens the view sideways only")
{
    const Camera camera;
    CHECK(nearly_equal(camera.ray_at(1.0, 0.0, 2.0).direction, normalized({2, 0, -1}), 1e-15));
    CHECK(nearly_equal(camera.ray_at(0.0, 1.0, 2.0).direction, normalized({0, 1, -1}), 1e-15));
}

TEST_CASE("camera: forward and up set the orientation")
{
    // Looking along +x with +y up puts +z on the right.
    const Camera sideways({0, 0, 0}, {1, 0, 0}, {0, 1, 0}, 90.0);
    CHECK(nearly_equal(sideways.ray_at(0.0, 0.0).direction, {1, 0, 0}, 1e-15));
    CHECK(nearly_equal(sideways.ray_at(1.0, 0.0).direction, normalized({1, 0, 1}), 1e-15));
    CHECK(nearly_equal(sideways.ray_at(0.0, 1.0).direction, normalized({1, 1, 0}), 1e-15));

    // Rolling the camera so that +x is up puts -y on the right.
    const Camera rolled({0, 0, 0}, {0, 0, -1}, {1, 0, 0}, 90.0);
    CHECK(nearly_equal(rolled.ray_at(0.0, 1.0).direction, normalized({1, 0, -1}), 1e-15));
    CHECK(nearly_equal(rolled.ray_at(1.0, 0.0).direction, normalized({0, -1, -1}), 1e-15));
}

TEST_CASE("camera: forward and up need not be unit length or perpendicular")
{
    const Camera plain;
    const Camera sloppy({0, 0, 0}, {0, 0, -5}, {0, 3, -1}, 90.0);
    for (const double x : {-1.0, 0.25, 1.0}) {
        for (const double y : {-1.0, 0.5, 1.0}) {
            CHECK(nearly_equal(sloppy.ray_at(x, y).direction, plain.ray_at(x, y).direction, 1e-15));
        }
    }
}

TEST_CASE("camera: settings that give no picture are rejected")
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const Vec3 forward{0, 0, -1};
    const Vec3 up{0, 1, 0};

    for (const double fov : {0.0, 180.0, -10.0, 270.0, nan}) {
        CHECK_THROWS_AS(Camera({0, 0, 0}, forward, up, fov), std::invalid_argument);
    }
    CHECK_THROWS_AS(Camera({0, 0, 0}, {0, 0, 0}, up, 60.0), std::invalid_argument);
    CHECK_THROWS_AS(Camera({0, 0, 0}, forward, {0, 0, 0}, 60.0), std::invalid_argument);
    CHECK_THROWS_AS(Camera({0, 0, 0}, forward, {0, 0, 4}, 60.0), std::invalid_argument);
    CHECK_THROWS_AS(Camera({nan, 0, 0}, forward, up, 60.0), std::invalid_argument);
    CHECK_THROWS_AS(Camera({0, 0, 0}, {0, nan, -1}, up, 60.0), std::invalid_argument);
}
