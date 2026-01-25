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
    const Ray center = camera.generate_ray(0.0, 0.0);
    CHECK(nearly_equal(center.origin, {0, 0, 0}, 0.0));
    CHECK(nearly_equal(center.direction, {0, 0, -1}, 1e-15));

    // With a 90 degree field of view the image edges are 45 degrees off axis.
    CHECK(nearly_equal(camera.generate_ray(1.0, 0.0).direction, normalized({1, 0, -1}), 1e-15));
    CHECK(nearly_equal(camera.generate_ray(-1.0, 0.0).direction, normalized({-1, 0, -1}), 1e-15));
    CHECK(nearly_equal(camera.generate_ray(0.0, 1.0).direction, normalized({0, 1, -1}), 1e-15));
    CHECK(nearly_equal(camera.generate_ray(0.0, -1.0).direction, normalized({0, -1, -1}), 1e-15));
}

TEST_CASE("camera: every ray starts at the camera and has unit length")
{
    const Camera camera({1, 2, 3}, {0.3, -0.2, -1}, {0, 1, 0}, 50.0);
    for (const double x : {-1.0, -0.3, 0.0, 0.8}) {
        for (const double y : {-1.0, 0.1, 1.0}) {
            const Ray ray = camera.generate_ray(x, y, 1.5);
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
        CHECK_NEAR(dot(camera.generate_ray(0.0, 1.0).direction, forward), std::cos(half_angle),
                   1e-12);
        CHECK_NEAR(dot(camera.generate_ray(0.0, -1.0).direction, forward), std::cos(half_angle),
                   1e-12);
    }
}

TEST_CASE("camera: the aspect ratio widens the view sideways only")
{
    const Camera camera;
    CHECK(
        nearly_equal(camera.generate_ray(1.0, 0.0, 2.0).direction, normalized({2, 0, -1}), 1e-15));
    CHECK(
        nearly_equal(camera.generate_ray(0.0, 1.0, 2.0).direction, normalized({0, 1, -1}), 1e-15));
}

TEST_CASE("camera: forward and up set the orientation")
{
    // Looking along +x with +y up puts +z on the right.
    const Camera sideways({0, 0, 0}, {1, 0, 0}, {0, 1, 0}, 90.0);
    CHECK(nearly_equal(sideways.generate_ray(0.0, 0.0).direction, {1, 0, 0}, 1e-15));
    CHECK(nearly_equal(sideways.generate_ray(1.0, 0.0).direction, normalized({1, 0, 1}), 1e-15));
    CHECK(nearly_equal(sideways.generate_ray(0.0, 1.0).direction, normalized({1, 1, 0}), 1e-15));

    // Rolling the camera so that +x is up puts -y on the right.
    const Camera rolled({0, 0, 0}, {0, 0, -1}, {1, 0, 0}, 90.0);
    CHECK(nearly_equal(rolled.generate_ray(0.0, 1.0).direction, normalized({1, 0, -1}), 1e-15));
    CHECK(nearly_equal(rolled.generate_ray(1.0, 0.0).direction, normalized({0, -1, -1}), 1e-15));
}

TEST_CASE("camera: forward and up need not be unit length or perpendicular")
{
    const Camera plain;
    const Camera sloppy({0, 0, 0}, {0, 0, -5}, {0, 3, -1}, 90.0);
    for (const double x : {-1.0, 0.25, 1.0}) {
        for (const double y : {-1.0, 0.5, 1.0}) {
            CHECK(nearly_equal(sloppy.generate_ray(x, y).direction,
                               plain.generate_ray(x, y).direction, 1e-15));
        }
    }
}

TEST_CASE("camera: rays start all over the lens and meet where things are sharp")
{
    const Camera camera({0, 0, 0}, {0, 0, -1}, {0, 1, 0}, 90.0,
                        {.radius = 0.5, .focus_distance = 2.0});
    CHECK(camera.has_lens());

    // The middle of the image is sharp at (0, 0, -2).
    const Ray centre = camera.generate_ray(0.0, 0.0);
    CHECK(nearly_equal(centre.origin, {0, 0, 0}, 0.0));
    CHECK(nearly_equal(centre.direction, {0, 0, -1}, 1e-15));
    const Ray right = camera.generate_ray(0.0, 0.0, 1.0, {1.0, 0.0});
    CHECK(nearly_equal(right.origin, {0.5, 0, 0}, 1e-15));
    CHECK(nearly_equal(right.direction, normalized({-0.5, 0, -2}), 1e-15));
    const Ray top = camera.generate_ray(0.0, 0.0, 1.0, {0.0, 1.0});
    CHECK(nearly_equal(top.origin, {0, 0.5, 0}, 1e-15));
    CHECK(nearly_equal(top.direction, normalized({0, -0.5, -2}), 1e-15));

    // The right edge is sharp at (2, 0, -2), and at (3, 0, -2) in a wider image.
    CHECK(nearly_equal(camera.generate_ray(1.0, 0.0, 1.0, {0.0, 1.0}).direction,
                       normalized({2, -0.5, -2}), 1e-15));
    CHECK(nearly_equal(camera.generate_ray(1.0, 0.0, 1.5, {0.0, 1.0}).direction,
                       normalized({3, -0.5, -2}), 1e-15));
}

TEST_CASE("camera: the lens and the sharp plane face the way the camera does")
{
    const Vec3 position{1, 2, 3};
    const Vec3 forward = normalized({0.3, -0.2, -1});
    const Camera pinhole(position, forward, {0, 1, 0}, 50.0);
    const Camera camera(position, forward, {0, 1, 0}, 50.0,
                        {.radius = 0.25, .focus_distance = 5.0});
    for (const double x : {-1.0, 0.0, 0.7}) {
        for (const double y : {-0.4, 1.0}) {
            const Ray centre = pinhole.generate_ray(x, y, 1.5);
            const Vec3 sharp = centre.at(5.0 / dot(centre.direction, forward));
            for (const Vec2 place : {Vec2{0.6, 0.8}, {-1.0, 0.0}, {0.1, -0.3}, {}}) {
                const Ray ray = camera.generate_ray(x, y, 1.5, place);
                const Vec3 offset = ray.origin - position;
                CHECK_NEAR(dot(offset, forward), 0.0, 1e-14);
                CHECK_NEAR(length(offset), 0.25 * std::hypot(place.x, place.y), 1e-14);
                CHECK_NEAR(length(ray.direction), 1.0, 1e-15);
                CHECK(nearly_equal(ray.at(5.0 / dot(ray.direction, forward)), sharp, 1e-13));
            }
        }
    }
}

TEST_CASE("camera: without a lens all rays start at one point")
{
    const Camera camera({1, 2, 3}, {0, 0, -1}, {0, 1, 0}, 60.0, {.focus_distance = 4.0});
    const Camera plain({1, 2, 3}, {0, 0, -1}, {0, 1, 0}, 60.0);
    CHECK(!camera.has_lens());
    CHECK(!plain.has_lens());
    const Ray ray = camera.generate_ray(0.3, -0.7, 1.5, {1.0, 0.0});
    CHECK(nearly_equal(ray.origin, {1, 2, 3}, 0.0));
    CHECK(nearly_equal(ray.direction, plain.generate_ray(0.3, -0.7, 1.5).direction, 0.0));
}

TEST_CASE("camera: a lens that cannot be is rejected")
{
    const auto with_lens = [](Lens lens) {
        return Camera({0, 0, 0}, {0, 0, -1}, {0, 1, 0}, 60.0, lens);
    };
    const double nan = std::numeric_limits<double>::quiet_NaN();
    for (const double radius : {-0.1, test::infinity, nan}) {
        CHECK_THROWS_AS(with_lens({.radius = radius}), std::invalid_argument);
    }
    for (const double distance : {0.0, -1.0, test::infinity, nan}) {
        CHECK_THROWS_AS(with_lens({.radius = 0.1, .focus_distance = distance}),
                        std::invalid_argument);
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
