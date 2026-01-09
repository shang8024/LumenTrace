#include "support.h"

#include "geometry/quad.h"
#include "geometry/sphere.h"
#include "math/transform.h"
#include "scene/scene.h"

#include <cmath>
#include <memory>
#include <stdexcept>

using namespace lt;
using test::nearly_equal;

namespace {

bool hits_at(const Shape& shape, const Ray& ray, double t_min, double t_max, double expected_t)
{
    const std::optional<Hit> hit = shape.intersect(ray, t_min, t_max);
    return hit && std::abs(hit->t - expected_t) < 1e-12;
}

// A unit sphere at z = 3 in front of a square at z = 5, seen from the origin.
Scene sphere_before_quad(bool sphere_first)
{
    Scene scene;
    const auto add_sphere = [&] {
        scene.add(std::make_unique<Sphere>(Vec3{0, 0, 3}, 1.0), Material{.color = {1, 0, 0}});
    };
    const auto add_quad = [&] {
        scene.add(std::make_unique<Quad>(Transform::translate({0, 0, 5})));
    };

    if (sphere_first) {
        add_sphere();
        add_quad();
    } else {
        add_quad();
        add_sphere();
    }
    return scene;
}

}  // namespace

TEST_CASE("sphere: a ray from outside hits the near side")
{
    const Sphere sphere({0, 0, 3}, 1.0);
    const std::optional<Hit> hit = sphere.intersect({{0, 0, 0}, {0, 0, 1}}, 0.0, 10.0);
    REQUIRE(hit.has_value());
    CHECK_NEAR(hit->t, 2.0, 1e-12);
    CHECK(nearly_equal(hit->point, {0, 0, 2}, 1e-12));
    CHECK(nearly_equal(hit->normal, {0, 0, -1}, 1e-12));
    CHECK(hit->front_face);
}

TEST_CASE("sphere: the search range decides which root counts")
{
    const Sphere sphere({0, 0, 3}, 1.0);
    const Ray ray{{0, 0, 0}, {0, 0, 1}};
    CHECK(hits_at(sphere, ray, 2.5, 10.0, 4.0));  // The near root is out of range.
    CHECK(!sphere.intersect(ray, 0.0, 2.0));      // The range leaves out its ends.
    CHECK(!sphere.intersect({{0, 0, 0}, {0, 0, -1}}, 0.0, 10.0));  // Behind the ray.
}

TEST_CASE("sphere: a ray from inside leaves through the far side")
{
    const Sphere sphere({0, 0, 3}, 1.0);
    const std::optional<Hit> hit = sphere.intersect({{0, 0, 3}, {0, 0, 1}}, 0.0, 10.0);
    REQUIRE(hit.has_value());
    CHECK_NEAR(hit->t, 1.0, 1e-12);
    CHECK(nearly_equal(hit->normal, {0, 0, 1}, 1e-12));  // Still pointing out.
    CHECK(!hit->front_face);
}

TEST_CASE("sphere: t counts in lengths of the ray direction")
{
    // Semi-axes 2, 0.5 and 1.5 around (3, 1, 5). The ray direction has length 2.
    const Sphere stretched(Transform::from_axes({2, 0, 0}, {0, 0.5, 0}, {0, 0, 1.5}, {3, 1, 5}));
    const Ray ray{{3, 1, 0}, {0, 0, 2}};
    CHECK(hits_at(stretched, ray, 0.0, 10.0, 1.75));
    CHECK(hits_at(stretched, ray, 2.0, 10.0, 3.25));
    CHECK(!stretched.intersect(ray, 0.0, 1.0));
    CHECK(hits_at(stretched, {{3, 1, 5}, {0, 0, 2}}, 0.0, 10.0, 0.75));
}

TEST_CASE("sphere: shear and mirroring keep hits and misses right")
{
    const Sphere sheared(Transform::from_axes({0, 2, 0}, {-1, 1, 0}, {0, 1, -3}, {4, -2, 7}));
    CHECK(hits_at(sheared, {{4, -5, 16}, {0, 2, -6}}, 0.0, 10.0, 1.0));
    CHECK(!sheared.intersect({{4, -1, 16}, {0, 2, -6}}, 0.0, 10.0));
}

TEST_CASE("sphere: normals of a sheared ellipsoid follow the surface")
{
    const Transform placement =
        Transform::from_axes({1.3, 0.75, 0}, {-0.3, 0.52, 0.4}, {0.2, 0, 1}, {-0.7, -0.1, 4.2});
    const Sphere ellipsoid(placement);

    // The surface is where this function is zero. Its gradient points out of
    // the surface, and is found here without using the code under test.
    const auto surface = [&](Vec3 point) {
        const Vec3 local = placement.point_to_local(point);
        return dot(local, local) - 1.0;
    };
    const auto gradient = [&](Vec3 point) {
        const double h = 1e-6;
        return Vec3{
            surface(point + Vec3{h, 0, 0}) - surface(point - Vec3{h, 0, 0}),
            surface(point + Vec3{0, h, 0}) - surface(point - Vec3{0, h, 0}),
            surface(point + Vec3{0, 0, h}) - surface(point - Vec3{0, 0, h}),
        };
    };

    // Aim at points inside the ellipsoid from the origin, which is outside.
    for (const Vec3 target : {Vec3{-0.7, -0.1, 4.2}, Vec3{-0.2, 0.3, 4.0}, Vec3{-1.3, -0.5, 4.5},
                              Vec3{-0.6, 0.2, 3.6}}) {
        const std::optional<Hit> hit =
            ellipsoid.intersect({{0, 0, 0}, normalized(target)}, 0.0, 100.0);
        REQUIRE(hit.has_value());
        CHECK_NEAR(surface(hit->point), 0.0, 1e-9);
        CHECK_NEAR(length(hit->normal), 1.0, 1e-12);
        CHECK(nearly_equal(hit->normal, normalized(gradient(hit->point)), 1e-6));
        CHECK(hit->front_face);
    }
}

TEST_CASE("sphere: the radius must be positive")
{
    CHECK_THROWS_AS(Sphere({0, 0, 0}, 0.0), std::invalid_argument);
    CHECK_THROWS_AS(Sphere({0, 0, 0}, -1.0), std::invalid_argument);
}

TEST_CASE("quad: hits inside and on the edge, misses outside")
{
    // A parallelogram in the plane z = 5.
    const Quad quad(Transform::from_axes({2, 0, 0}, {1, 1, 0}, {0, 0, 1}, {0, 0, 5}));
    const Ray center{{0, 0, 0}, {0, 0, 1}};
    CHECK(hits_at(quad, center, 0.0, 10.0, 5.0));
    CHECK(hits_at(quad, {{3, 1, 0}, {0, 0, 1}}, 0.0, 10.0, 5.0));  // A corner.
    CHECK(!quad.intersect({{3.1, 1, 0}, {0, 0, 1}}, 0.0, 10.0));  // Past the side.
    CHECK(!quad.intersect({{1, 1.1, 0}, {0, 0, 1}}, 0.0, 10.0));  // Past the top.
    CHECK(!quad.intersect({{0, 0, 0}, {1, 0, 0}}, 0.0, 10.0));   // Along the plane.
    CHECK(!quad.intersect({{0, 0, 0}, {0, 0, -1}}, 0.0, 10.0));  // Behind the ray.
    CHECK(!quad.intersect(center, 0.0, 4.0));
}

TEST_CASE("quad: the front is the +z side and the normal never flips")
{
    const Quad quad(Transform::translate({0, 0, 5}));
    const std::optional<Hit> from_front = quad.intersect({{0, 0, 9}, {0, 0, -1}}, 0.0, 10.0);
    const std::optional<Hit> from_back = quad.intersect({{0, 0, 0}, {0, 0, 1}}, 0.0, 10.0);
    REQUIRE(from_front.has_value());
    REQUIRE(from_back.has_value());
    CHECK(nearly_equal(from_front->normal, {0, 0, 1}, 0.0));
    CHECK(from_front->front_face);
    CHECK(nearly_equal(from_back->normal, {0, 0, 1}, 0.0));
    CHECK(!from_back->front_face);
}

TEST_CASE("quad: a sheared quad keeps the normal of its plane")
{
    // The object's z axis leans over, yet the square still lies in z = 0.
    const Quad quad(Transform::from_axes({1, 0, 0}, {0, 1, 0}, {0, 1, 1}));
    const std::optional<Hit> hit = quad.intersect({{0.25, 0.25, 3}, {0, 0, -1}}, 0.0, 10.0);
    REQUIRE(hit.has_value());
    CHECK(nearly_equal(hit->point, {0.25, 0.25, 0}, 1e-15));
    CHECK(nearly_equal(hit->normal, {0, 0, 1}, 1e-15));
}

TEST_CASE("scene: the nearest object wins in either order")
{
    for (const bool sphere_first : {true, false}) {
        const Scene scene = sphere_before_quad(sphere_first);
        const SceneObject& sphere = scene.objects[sphere_first ? 0 : 1];

        const std::optional<SceneHit> hit = scene.closest_hit({{0, 0, 0}, {0, 0, 1}}, 0.0, 10.0);
        REQUIRE(hit.has_value());
        CHECK(hit->object == &sphere);
        CHECK_NEAR(hit->hit.t, 2.0, 1e-12);
        CHECK_NEAR(hit->object->material.color.r, 1.0, 0.0);
    }
}

TEST_CASE("scene: hits outside the search range do not count")
{
    const Scene scene = sphere_before_quad(true);
    const Ray ray{{0, 0, 0}, {0, 0, 1}};
    CHECK(!scene.closest_hit(ray, 0.0, 1.5));

    // Past both sides of the sphere, only the quad is left.
    const std::optional<SceneHit> beyond = scene.closest_hit(ray, 4.5, 10.0);
    REQUIRE(beyond.has_value());
    CHECK(beyond->object == &scene.objects[1]);
    CHECK_NEAR(beyond->hit.t, 5.0, 1e-12);
}
