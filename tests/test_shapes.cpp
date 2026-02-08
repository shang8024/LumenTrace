#include "support.h"

#include "core/ray.h"
#include "core/transform.h"
#include "scene/scene.h"
#include "scene/shape.h"
#include "scene/texture.h"

#include <cmath>
#include <memory>
#include <numbers>
#include <random>
#include <sstream>
#include <stdexcept>

using namespace lt;
using test::nearly_equal;

namespace {

bool hits_at(const Shape& shape, const Ray& ray, double t_min, double t_max, double expected_t)
{
    const std::optional<Hit> hit = shape.intersect(ray, t_min, t_max);
    return hit && std::abs(hit->t - expected_t) < 1e-12;
}

// Random numbers that are the same on every run and every compiler.
class Random {
public:
    double uniform(double low, double high)
    {
        return low + (high - low) * (static_cast<double>(bits_()) / 4294967296.0);
    }

    Vec3 unit_vector()
    {
        for (;;) {
            const double x = uniform(-1, 1);
            const double y = uniform(-1, 1);
            const double z = uniform(-1, 1);
            const double squared = x * x + y * y + z * z;
            if (squared > 0.01 && squared <= 1.0) {
                return normalized({x, y, z});
            }
        }
    }

private:
    std::mt19937 bits_{1};
};

// Calls check(shape) for a shape of each kind.
template <typename Check>
void for_each_kind(const Transform& object_to_world, Check check)
{
    check(Quad{object_to_world});
    check(Sphere{object_to_world});
    check(Cylinder{object_to_world});
}

// Stretched unevenly, sheared, turned and moved.
Transform uneven_placement()
{
    return Transform::translate({3, -1, 2}) * Transform::rotate_z(40) * Transform::rotate_x(25) *
           Transform::from_axes({1.5, 0, 0}, {0.4, 0.7, 0}, {0, 0.3, 2});
}

struct Departures {
    int rays = 0;
    int self_hits = 0;
};

// Find points on a shape by shooting rays at it from all around. Send a ray
// from each point away from the surface, on the side its normal points to. No
// shape here bends toward that side, so a hit is always a mistake.
Departures leave_surface(const Shape& shape, const Transform& object_to_world, int count)
{
    Random random;
    Departures result;
    for (int i = 0; i < count; ++i) {
        const Vec3 eye = object_to_world.point_to_world(5.0 * random.unit_vector());
        const Vec3 target = object_to_world.point_to_world(random.unit_vector());
        const Ray ray{eye, normalized(target - eye)};
        const std::optional<Hit> hit = shape.intersect(ray, 0.0, test::infinity);
        if (!hit) {
            continue;
        }

        const Vec3 any_direction = random.unit_vector();
        const Vec3 direction =
            dot(any_direction, hit->geometric_normal) < 0.0 ? -any_direction : any_direction;
        const Ray leaving = spawn_ray(hit->point, hit->geometric_normal, direction);
        result.rays += 1;
        result.self_hits += shape.intersect(leaving, 0.0, test::infinity) ? 1 : 0;
    }
    return result;
}

void expect_uv(Vec2 actual, Vec2 expected, const char* file, int line)
{
    if (!(std::abs(actual.x - expected.x) < 1e-12 && std::abs(actual.y - expected.y) < 1e-12)) {
        std::ostringstream message;
        message << "uv is (" << actual.x << ", " << actual.y << "), expected (" << expected.x
                << ", " << expected.y << ")";
        check::fail(file, line, message.str());
    }
}

// The uv at a hit must be the two values given after it.
#define CHECK_UV(uv, ...) expect_uv((uv), Vec2{__VA_ARGS__}, __FILE__, __LINE__)

// Where a ray that is certain to hit a shape does so.
Vec2 uv_hit(const Shape& shape, const Ray& ray)
{
    const std::optional<Hit> hit = shape.intersect(ray, 0.0, 100.0);
    REQUIRE(hit.has_value());
    return hit->uv;
}

// How much u and v grow on a small step along a surface, for each unit of the way.
Vec2 growth_along(const Shape& shape, const Hit& hit, Vec3 direction)
{
    const double step = 1e-6;
    const Vec3 above = hit.point + step * normalized(direction) + hit.geometric_normal;
    const Vec2 uv = uv_hit(shape, {above, -hit.geometric_normal});
    return {(uv.x - hit.uv.x) / step, (uv.y - hit.uv.y) / step};
}

// The direction in which function grows fastest at a point, by central
// differences. Its length is not meaningful.
template <typename Function>
Vec3 gradient(const Function& function, Vec3 point)
{
    const double h = 1e-6;
    return {
        function(point + Vec3{h, 0, 0}) - function(point - Vec3{h, 0, 0}),
        function(point + Vec3{0, h, 0}) - function(point - Vec3{0, h, 0}),
        function(point + Vec3{0, 0, h}) - function(point - Vec3{0, 0, h}),
    };
}

// A unit sphere at z = 3 in front of a square at z = 5, seen from the origin.
Scene sphere_before_quad(bool sphere_first)
{
    Scene scene;
    const auto add_sphere = [&] {
        scene.add_object(std::make_unique<Sphere>(Vec3{0, 0, 3}, 1.0),
                         Material{.color = {1, 0, 0}});
    };
    const auto add_quad = [&] {
        scene.add_object(std::make_unique<Quad>(Transform::translate({0, 0, 5})));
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
    CHECK(nearly_equal(hit->geometric_normal, {0, 0, -1}, 1e-12));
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
    CHECK(nearly_equal(hit->geometric_normal, {0, 0, 1}, 1e-12));  // Still pointing out.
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
    const Transform object_to_world =
        Transform::from_axes({1.3, 0.75, 0}, {-0.3, 0.52, 0.4}, {0.2, 0, 1}, {-0.7, -0.1, 4.2});
    const Sphere ellipsoid(object_to_world);

    // The surface is where this function is zero. Its gradient points out of
    // the surface, and is found here without using the code under test.
    const auto surface = [&](Vec3 point) {
        const Vec3 local = object_to_world.point_to_local(point);
        return dot(local, local) - 1.0;
    };

    // Aim at points inside the ellipsoid from the origin, which is outside.
    for (const Vec3 target : {Vec3{-0.7, -0.1, 4.2}, Vec3{-0.2, 0.3, 4.0}, Vec3{-1.3, -0.5, 4.5},
                              Vec3{-0.6, 0.2, 3.6}}) {
        const std::optional<Hit> hit =
            ellipsoid.intersect({{0, 0, 0}, normalized(target)}, 0.0, 100.0);
        REQUIRE(hit.has_value());
        CHECK_NEAR(surface(hit->point), 0.0, 1e-9);
        CHECK_NEAR(length(hit->geometric_normal), 1.0, 1e-12);
        CHECK(nearly_equal(hit->geometric_normal, normalized(gradient(surface, hit->point)), 1e-6));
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
    CHECK(nearly_equal(from_front->geometric_normal, {0, 0, 1}, 0.0));
    CHECK(from_front->front_face);
    CHECK(nearly_equal(from_back->geometric_normal, {0, 0, 1}, 0.0));
    CHECK(!from_back->front_face);
}

TEST_CASE("quad: a sheared quad keeps the normal of its plane")
{
    // The object's z axis leans over, yet the square still lies in z = 0.
    const Quad quad(Transform::from_axes({1, 0, 0}, {0, 1, 0}, {0, 1, 1}));
    const std::optional<Hit> hit = quad.intersect({{0.25, 0.25, 3}, {0, 0, -1}}, 0.0, 10.0);
    REQUIRE(hit.has_value());
    CHECK(nearly_equal(hit->point, {0.25, 0.25, 0}, 1e-15));
    CHECK(nearly_equal(hit->geometric_normal, {0, 0, 1}, 1e-15));
}

TEST_CASE("cylinder: a ray from outside hits the wall or a cap")
{
    const Cylinder cylinder(Transform{});

    const std::optional<Hit> wall = cylinder.intersect({{0, 0.5, 5}, {0, 0, -1}}, 0.0, 10.0);
    REQUIRE(wall.has_value());
    CHECK_NEAR(wall->t, 4.0, 1e-12);
    CHECK(nearly_equal(wall->geometric_normal, {0, 0, 1}, 1e-12));
    CHECK(wall->front_face);

    const std::optional<Hit> top = cylinder.intersect({{0.3, 5, 0.2}, {0, -1, 0}}, 0.0, 10.0);
    REQUIRE(top.has_value());
    CHECK_NEAR(top->t, 4.0, 1e-12);
    CHECK(nearly_equal(top->geometric_normal, {0, 1, 0}, 0.0));
    CHECK(top->front_face);

    const std::optional<Hit> bottom = cylinder.intersect({{0.3, -5, 0.2}, {0, 1, 0}}, 0.0, 10.0);
    REQUIRE(bottom.has_value());
    CHECK_NEAR(bottom->t, 4.0, 1e-12);
    CHECK(nearly_equal(bottom->geometric_normal, {0, -1, 0}, 0.0));
    CHECK(bottom->front_face);
}

TEST_CASE("cylinder: a ray from inside leaves through the wall or a cap")
{
    const Cylinder cylinder(Transform{});
    const struct {
        Vec3 direction;
        double t;
        Vec3 normal;
    } exits[] = {
        {{1, 0, 0}, 1.0, {1, 0, 0}},
        {{0, 0, -2}, 0.5, {0, 0, -1}},
        {{0, 1, 0}, 1.0, {0, 1, 0}},
        {{0, -1, 0}, 1.0, {0, -1, 0}},
        {{0.5, 1, 0}, 1.0, {0, 1, 0}},   // Reaches the cap before the wall.
        {{1, 0.5, 0}, 1.0, {1, 0, 0}},   // Reaches the wall before the cap.
    };
    for (const auto& exit : exits) {
        const std::optional<Hit> hit = cylinder.intersect({{0, 0, 0}, exit.direction}, 0.0, 10.0);
        REQUIRE(hit.has_value());
        CHECK_NEAR(hit->t, exit.t, 1e-12);
        CHECK(nearly_equal(hit->geometric_normal, exit.normal, 1e-12));
        CHECK(!hit->front_face);
    }
}

TEST_CASE("cylinder: the search range decides which side counts")
{
    // In through the top at t = 2, out through the wall at t = 10 / 3.
    const Cylinder cylinder(Transform{});
    const Ray ray{{0, 3, 0}, {0.3, -1, 0}};
    CHECK(hits_at(cylinder, ray, 0.0, 10.0, 2.0));
    CHECK(hits_at(cylinder, ray, 2.0, 10.0, 10.0 / 3.0));  // The range leaves out its ends.
    CHECK(!cylinder.intersect(ray, 0.0, 2.0));
    CHECK(!cylinder.intersect(ray, 2.0, 10.0 / 3.0));
    CHECK(!cylinder.intersect(ray, 4.0, 10.0));
    CHECK(!cylinder.intersect({{0, 3, 0}, {-0.3, 1, 0}}, 0.0, 10.0));  // Behind the ray.
}

TEST_CASE("cylinder: the wall ends at the caps and the caps end at the wall")
{
    const Cylinder cylinder(Transform{});
    CHECK(!cylinder.intersect({{-3, 1.1, 0}, {1, 0, 0}}, 0.0, 10.0));   // Above the top.
    CHECK(!cylinder.intersect({{-3, -1.1, 0}, {1, 0, 0}}, 0.0, 10.0));  // Below the bottom.
    CHECK(!cylinder.intersect({{1.1, 5, 0}, {0, -1, 0}}, 0.0, 10.0));   // Beside the wall.
    CHECK(!cylinder.intersect({{0, 0, 1.1}, {1, 0.1, 0}}, 0.0, 10.0));  // Past the wall.

    // Over the wall from x = -1 to x = 1, and still above the top at the end.
    CHECK(!cylinder.intersect({{-3, 2, 0}, {1, -0.2, 0}}, 0.0, 10.0));
    // Through the top's plane at x = -1.9, outside the cap. Then into the wall.
    CHECK(hits_at(cylinder, {{-3, 2, 0}, {1, -0.9, 0}}, 0.0, 10.0, 2.0));
}

TEST_CASE("cylinder: a hit on the rim belongs to the wall")
{
    const Cylinder cylinder(Transform{});
    const std::optional<Hit> into = cylinder.intersect({{-3, 3, 0}, {1, -1, 0}}, 0.0, 10.0);
    REQUIRE(into.has_value());
    CHECK_NEAR(into->t, 2.0, 1e-12);
    CHECK(nearly_equal(into->geometric_normal, {-1, 0, 0}, 1e-12));
    CHECK(into->front_face);

    const std::optional<Hit> out = cylinder.intersect({{0, 0, 0}, {1, 1, 0}}, 0.0, 10.0);
    REQUIRE(out.has_value());
    CHECK_NEAR(out->t, 1.0, 1e-12);
    CHECK(nearly_equal(out->geometric_normal, {1, 0, 0}, 1e-12));
    CHECK(!out->front_face);

    // Level with the top, and down along the wall.
    CHECK(hits_at(cylinder, {{-3, 1, 0}, {1, 0, 0}}, 0.0, 10.0, 2.0));
    CHECK(hits_at(cylinder, {{1, 3, 0}, {0, -1, 0}}, 0.0, 10.0, 2.0));
}

TEST_CASE("cylinder: no ray slips in between the wall and a cap")
{
    // Aim from outside at points on the rim pulled in by a few rounding
    // errors. Every such ray passes through the solid.
    const Cylinder cylinder(Transform{});
    Random random;
    int misses = 0;
    for (int i = 0; i < 20000; ++i) {
        const double angle = random.uniform(0.0, 2.0 * std::numbers::pi);
        const double height = i % 2 == 0 ? 1.0 : -1.0;
        const Vec3 rim{std::cos(angle), height, std::sin(angle)};
        const double x = random.uniform(-4, 4);
        const double z = random.uniform(-4, 4);
        const Vec3 eye{x, height * random.uniform(1.5, 4), z};
        const Vec3 target = rim * (1.0 - 1e-12);
        misses += cylinder.intersect({eye, normalized(target - eye)}, 0.0, 100.0) ? 0 : 1;
    }
    CHECK(misses == 0);
}

TEST_CASE("cylinder: normals follow the surface through rotation and uneven scale")
{
    const Transform object_to_world = Transform::translate({0.4, -0.3, -6}) *
                                      Transform::rotate_z(25) * Transform::rotate_x(40) *
                                      Transform::scale({1.5, 0.8, 0.6});
    const Cylinder cylinder(object_to_world);

    // Each part of the surface is where one function is zero. The gradient of
    // that function is the normal, found without using the code under test.
    const auto wall = [&](Vec3 point) {
        const Vec3 local = object_to_world.point_to_local(point);
        return local.x * local.x + local.z * local.z - 1.0;
    };
    const auto caps = [&](Vec3 point) {
        const double y = object_to_world.point_to_local(point).y;
        return y * y - 1.0;
    };

    int wall_hits = 0;
    int cap_hits = 0;
    for (const Vec3 local_target : {Vec3{0, 0, 0}, Vec3{0.6, 0.9, 0.3}, Vec3{-0.7, 0.8, -0.2},
                                    Vec3{0.2, -0.6, 0.9}, Vec3{-0.4, 0.95, 0.5}}) {
        const Vec3 target = object_to_world.point_to_world(local_target);
        const std::optional<Hit> hit =
            cylinder.intersect({{0, 0, 0}, normalized(target)}, 0.0, 100.0);
        REQUIRE(hit.has_value());
        CHECK(hit->t < length(target));
        CHECK(hit->front_face);

        const bool on_wall = std::abs(wall(hit->point)) < 1e-9;
        (on_wall ? wall_hits : cap_hits) += 1;
        CHECK_NEAR(on_wall ? wall(hit->point) : caps(hit->point), 0.0, 1e-9);
        const Vec3 expected = on_wall ? gradient(wall, hit->point) : gradient(caps, hit->point);
        CHECK(nearly_equal(hit->geometric_normal, normalized(expected), 1e-6));
    }
    CHECK(wall_hits > 0);
    CHECK(cap_hits > 0);
}

TEST_CASE("uv: a picture goes around a sphere from pole to pole")
{
    const Sphere sphere(Transform{});
    const auto toward = [&](Vec3 direction) { return uv_hit(sphere, {{0, 0, 0}, direction}); };
    const double root3 = std::sqrt(3.0);
    CHECK_UV(toward({0, 0, 1}), 0.5, 0.5);
    CHECK_UV(toward({1, 0, 0}), 0.75, 0.5);
    CHECK_UV(toward({-1, 0, 0}), 0.25, 0.5);
    CHECK_UV(toward({1, 0, 1}), 0.625, 0.5);
    CHECK_UV(toward({0, 1, 1}), 0.5, 0.75);                   // 45 degrees north.
    CHECK_UV(toward({0, -1, root3}), 0.5, 1.0 / 3.0);         // 30 degrees south.
    CHECK_UV(toward({root3, 2, 1}), 0.5 + 1.0 / 6.0, 0.75);   // 60 degrees east.
    CHECK_NEAR(toward({0, 1, 0}).y, 1.0, 1e-12);
    CHECK_NEAR(toward({0, -1, 0}).y, 0.0, 1e-12);

    // The picture's edges meet at -z.
    CHECK(toward({-1e-6, 0, -1}).x < 1e-6);
    CHECK(toward({1e-6, 0, -1}).x > 1.0 - 1e-6);

    // It makes no difference that the ray comes from outside.
    CHECK_UV(uv_hit(sphere, {{5, 0, 5}, {-1, 0, -1}}), 0.625, 0.5);
}

TEST_CASE("uv: a picture covers a quad once")
{
    const Quad quad(Transform{});
    for (const double side : {1.0, -1.0}) {
        const auto at = [&](double x, double y) {
            return uv_hit(quad, {{x, y, 3 * side}, {0, 0, -side}});
        };
        CHECK_UV(at(-1, -1), 0, 0);
        CHECK_UV(at(1, -1), 1, 0);
        CHECK_UV(at(-1, 1), 0, 1);
        CHECK_UV(at(0.5, -0.2), 0.75, 0.4);
    }
}

TEST_CASE("uv: a picture goes around a cylinder's wall and covers each cap")
{
    const Cylinder cylinder(Transform{});
    const auto toward = [&](Vec3 direction) { return uv_hit(cylinder, {{0, 0, 0}, direction}); };
    CHECK_UV(toward({0, 0, 1}), 0.5, 0.5);
    CHECK_UV(toward({1, 0.5, 0}), 0.75, 0.75);
    CHECK_UV(toward({-1, -0.8, 0}), 0.25, 0.1);
    CHECK_UV(toward({0.3, 1, 0.2}), 0.65, 0.4);
    CHECK_UV(toward({0.3, -1, 0.2}), 0.65, 0.6);

    // The same from outside.
    CHECK_UV(uv_hit(cylinder, {{5, 0.5, 0}, {-1, 0, 0}}), 0.75, 0.75);
    CHECK_UV(uv_hit(cylinder, {{0.3, 5, 0.2}, {0, -1, 0}}), 0.65, 0.4);
    CHECK_UV(uv_hit(cylinder, {{0.3, -5, 0.2}, {0, 1, 0}}), 0.65, 0.6);
}

TEST_CASE("uv: a transform takes the picture along")
{
    const Transform object_to_world = Transform::translate({0.4, -0.3, -6}) *
                                      Transform::rotate_z(25) * Transform::rotate_x(40) *
                                      Transform::scale({1.5, 0.8, 0.6});
    const auto expect_same = [&](const Shape& plain, const Shape& placed) {
        for (const Vec3 target : {Vec3{0.1, 0.2, 0.3}, Vec3{-0.4, 0.3, 0.1}, Vec3{0.2, -0.5, 0}}) {
            const Vec3 eye{1, 2, 5};
            const Vec3 world_eye = object_to_world.point_to_world(eye);
            const Vec3 world_target = object_to_world.point_to_world(target);
            const Vec2 expected = uv_hit(plain, {eye, target - eye});
            CHECK_UV(uv_hit(placed, {world_eye, world_target - world_eye}), expected.x, expected.y);
        }
    };
    expect_same(Sphere(Transform{}), Sphere(object_to_world));
    expect_same(Cylinder(Transform{}), Cylinder(object_to_world));
    expect_same(Quad(Transform{}), Quad(object_to_world));
}

TEST_CASE("uv: a picture is not mirrored when seen from outside")
{
    const Sphere sphere(Transform{});
    const Cylinder cylinder(Transform{});
    const Quad quad(Transform{});
    for (const Shape* shape :
         {static_cast<const Shape*>(&sphere), static_cast<const Shape*>(&cylinder),
          static_cast<const Shape*>(&quad)}) {
        Random random;
        int checked = 0;
        int mirrored = 0;
        for (int i = 0; i < 4000; ++i) {
            // Three rays close together: one, one to its right and one above it.
            const Vec3 eye = 5.0 * random.unit_vector();
            const Vec3 forward = normalized(0.7 * random.unit_vector() - eye);
            const Vec3 right = normalized(cross(forward, random.unit_vector()));
            const Vec3 up = cross(right, forward);
            const auto hit = [&](Vec3 offset) {
                return shape->intersect({eye + 1e-4 * offset, forward}, 0.0, 100.0);
            };
            const std::optional<Hit> here = hit({});
            const std::optional<Hit> beside = hit(right);
            const std::optional<Hit> above = hit(up);
            if (!here || !beside || !above || !here->front_face) {
                continue;
            }

            // Leave out the rim of a cylinder, and the line where a picture's
            // edges meet.
            const Vec2 across{beside->uv.x - here->uv.x, beside->uv.y - here->uv.y};
            const Vec2 upward{above->uv.x - here->uv.x, above->uv.y - here->uv.y};
            if (dot(here->geometric_normal, beside->geometric_normal) < 0.9 ||
                dot(here->geometric_normal, above->geometric_normal) < 0.9 ||
                std::abs(across.x) > 0.5 || std::abs(upward.x) > 0.5) {
                continue;
            }

            ++checked;
            mirrored += across.x * upward.y - across.y * upward.x > 0.0 ? 0 : 1;
        }
        CHECK(checked > 500);
        CHECK(mirrored == 0);
    }
}

TEST_CASE("uv: a hit has the directions in which u and v grow")
{
    const Transform placements[] = {
        Transform{},
        Transform::translate({0.4, -0.3, -6}) * Transform::rotate_z(25) *
            Transform::rotate_x(40) * Transform::scale({1.5, 0.8, 0.6}),
        // Sheared and mirrored.
        Transform::from_axes({1.2, 0.3, 0}, {-0.4, 0.9, 0.2}, {0.1, 0, -1.1}),
    };
    for (const Transform& object_to_world : placements) {
        const Sphere sphere(object_to_world);
        const Cylinder cylinder(object_to_world);
        const Quad quad(object_to_world);
        for (const Shape* shape : {static_cast<const Shape*>(&sphere),
                                   static_cast<const Shape*>(&cylinder),
                                   static_cast<const Shape*>(&quad)}) {
            Random random;
            int checked = 0;
            for (int i = 0; i < 1000; ++i) {
                const Vec3 eye = object_to_world.point_to_world(5.0 * random.unit_vector());
                const Vec3 target = object_to_world.point_to_world(0.7 * random.unit_vector());
                const std::optional<Hit> hit =
                    shape->intersect({eye, normalized(target - eye)}, 0.0, 100.0);
                if (!hit || !hit->front_face) {
                    continue;
                }
                CHECK_NEAR(dot(hit->geometric_normal, normalized(hit->tangent_u)), 0.0, 1e-12);
                CHECK_NEAR(dot(hit->geometric_normal, normalized(hit->tangent_v)), 0.0, 1e-12);

                // Leave out the edges of the picture, and so a sphere's poles too.
                const auto is_inside = [](double place) { return std::abs(place - 0.5) < 0.45; };
                if (!is_inside(hit->uv.x) || !is_inside(hit->uv.y)) {
                    continue;
                }
                const Vec2 right = growth_along(*shape, *hit, hit->tangent_u);
                CHECK(right.x > 0.0);
                CHECK(std::abs(right.y) < 1e-3 * right.x);
                const Vec2 up = growth_along(*shape, *hit, hit->tangent_v);
                CHECK(up.y > 0.0);
                CHECK(std::abs(up.x) < 1e-3 * up.y);
                ++checked;
            }
            CHECK(checked > 200);
        }
    }
}

TEST_CASE("uv: the poles of a sphere have directions too")
{
    // They are on every meridian. The one through +z is where u is 0.5.
    const Sphere sphere(Transform{});
    for (const double y : {1.0, -1.0}) {
        const std::optional<Hit> pole = sphere.intersect({{0, 3 * y, 0}, {0, -y, 0}}, 0.0, 9.0);
        REQUIRE(pole.has_value());
        CHECK(nearly_equal(pole->tangent_u, {1, 0, 0}, 1e-15));
        CHECK(nearly_equal(pole->tangent_v, {0, 0, -y}, 1e-15));
    }
}

TEST_CASE("surface samples: a sample is where a ray meets the surface")
{
    for_each_kind(uneven_placement(), [](const Shape& shape) {
        for (int i = 0; i < 12; ++i) {
            for (int j = 0; j < 12; ++j) {
                const std::optional<SurfacePoint> sample =
                    shape.sample_surface((i + 0.37) / 12.0, (j + 0.61) / 12.0);
                REQUIRE(sample.has_value());
                CHECK_NEAR(length(sample->normal), 1.0, 1e-12);

                // A ray that arrives along the normal finds the same point, with the
                // same normal and the same place in a texture.
                const std::optional<Hit> hit = shape.intersect(
                    {sample->point + sample->normal, -sample->normal}, 0.0, infinity);
                REQUIRE(hit.has_value());
                CHECK_NEAR(hit->t, 1.0, 1e-9);
                CHECK(hit->front_face);
                CHECK(hit->shape == &shape);
                CHECK(nearly_equal(hit->geometric_normal, sample->normal, 1e-9));
                CHECK_NEAR(hit->uv.x, sample->uv.x, 1e-9);
                CHECK_NEAR(hit->uv.y, sample->uv.y, 1e-9);

                // The samples are as close together around the hit as around the sample.
                CHECK(sample->density > 0.0);
                CHECK_NEAR(shape.sample_density(*hit) / sample->density, 1.0, 1e-9);
            }
        }
    });
}

TEST_CASE("surface samples: a shape in its own space is covered evenly")
{
    // The density is 1 over the area: 4 for the square, 4 pi for the sphere, and 6 pi for
    // the cylinder, whose wall has 4 pi and whose caps have pi each.
    const double pi = std::numbers::pi;
    CHECK_NEAR(Quad{Transform{}}.sample_surface(0.3, 0.8)->density, 0.25, 1e-15);
    CHECK_NEAR(Sphere{Transform{}}.sample_surface(0.3, 0.8)->density, 0.25 / pi, 1e-15);
    CHECK_NEAR(Cylinder{Transform{}}.sample_surface(0.3, 0.8)->density, 1.0 / (6.0 * pi), 1e-15);
    CHECK_NEAR(Cylinder{Transform{}}.sample_surface(0.9, 0.8)->density, 1.0 / (6.0 * pi), 1e-15);

    // A sphere of twice the radius has four times the area.
    CHECK_NEAR(Sphere(Vec3{1, 2, 3}, 2.0).sample_surface(0.3, 0.8)->density, 0.0625 / pi, 1e-15);

    // As many samples fall on a part as it is large: 2/3 of them on the wall of the
    // cylinder and 1/6 on each cap, and 1/4 on the sphere above y = 0.5.
    const int side = 60;
    int on_wall = 0;
    int on_top = 0;
    int on_bottom = 0;
    int high = 0;
    const Sphere sphere{Transform{}};
    const Cylinder cylinder{Transform{}};
    for (int i = 0; i < side; ++i) {
        for (int j = 0; j < side; ++j) {
            const double u = (i + 0.5) / side;
            const double v = (j + 0.5) / side;
            const SurfacePoint on_cylinder = cylinder.sample_surface(u, v).value();
            on_wall += on_cylinder.normal.y == 0.0 ? 1 : 0;
            on_top += on_cylinder.normal.y > 0.0 ? 1 : 0;
            on_bottom += on_cylinder.normal.y < 0.0 ? 1 : 0;
            high += sphere.sample_surface(u, v)->point.y > 0.5 ? 1 : 0;
        }
    }
    CHECK(on_wall == side * side * 2 / 3);
    CHECK(on_top == side * side / 6);
    CHECK(on_bottom == side * side / 6);
    CHECK(high == side * side / 4);
}

TEST_CASE("surface samples: the density says how close together they are")
{
    // A transform that stretches a shape unevenly moves its samples apart unevenly. A
    // small step of u and one of v from a sample span a patch of the surface, and the
    // density there is 1 over the size of the patch for a step of 1.
    const double step = 1e-6;
    for (const Transform& placement : {Transform{}, uneven_placement()}) {
        for_each_kind(placement, [&](const Shape& shape) {
            const auto point = [&](double u, double v) {
                return shape.sample_surface(u, v).value().point;
            };

            // On a cylinder, three of these are on the wall and two on each cap.
            for (const double u : {0.1, 0.35, 0.6, 0.7, 0.79, 0.88, 0.98}) {
                for (const double v : {0.07, 0.41, 0.77}) {
                    const Vec3 across = point(u + step, v) - point(u - step, v);
                    const Vec3 up = point(u, v + step) - point(u, v - step);
                    const double patch = length(cross(across, up)) / (4.0 * step * step);
                    CHECK_NEAR(patch * shape.sample_surface(u, v)->density, 1.0, 1e-5);
                }
            }
        });
    }
}

TEST_CASE("bounds: a box just holds a shape")
{
    const auto has_box = [](const Shape& shape, Vec3 low, Vec3 high) {
        const Box box = shape.bounds();
        return nearly_equal(box.low, low, 1e-7) && nearly_equal(box.high, high, 1e-7);
    };

    const Transform moved = Transform::translate({10, 20, 30});
    CHECK(has_box(Sphere{moved}, {9, 19, 29}, {11, 21, 31}));
    CHECK(has_box(Quad{moved}, {9, 19, 30}, {11, 21, 30}));
    CHECK(has_box(Cylinder{moved}, {9, 19, 29}, {11, 21, 31}));

    const Transform stretched = Transform::scale({2, 3, 4});
    CHECK(has_box(Sphere{stretched}, {-2, -3, -4}, {2, 3, 4}));
    CHECK(has_box(Quad{stretched}, {-2, -3, 0}, {2, 3, 0}));
    CHECK(has_box(Cylinder{stretched}, {-2, -3, -4}, {2, 3, 4}));

    // Turned by 45 degrees, the square stands on a corner, and so does the cylinder when
    // it is seen from the side.
    const double root = std::numbers::sqrt2;
    const Transform turned = Transform::rotate_z(45);
    CHECK(has_box(Sphere{turned}, {-1, -1, -1}, {1, 1, 1}));
    CHECK(has_box(Quad{turned}, {-root, -root, 0}, {root, root, 0}));
    CHECK(has_box(Cylinder{turned}, {-root, -root, -1}, {root, root, 1}));
}

TEST_CASE("bounds: however a shape is placed, it fills its box and stays inside")
{
    for_each_kind(uneven_placement(), [](const Shape& shape) {
        // The box of many points of the surface.
        Box reached;
        for (int i = 0; i < 300; ++i) {
            for (int j = 0; j < 300; ++j) {
                const Vec3 point = shape.sample_surface(i / 299.0, j / 299.0)->point;
                reached.add({point, point});
            }
        }

        const Box box = shape.bounds();
        CHECK(box.low.x < reached.low.x && reached.high.x < box.high.x);
        CHECK(box.low.y < reached.low.y && reached.high.y < box.high.y);
        CHECK(box.low.z < reached.low.z && reached.high.z < box.high.z);
        CHECK(nearly_equal(reached.low, box.low, 1e-3));
        CHECK(nearly_equal(reached.high, box.high, 1e-3));
    });
}

TEST_CASE("bounds: a box grows to hold another one")
{
    Box box;
    CHECK_NEAR(box.surface_area(), 0.0, 0.0);

    // An empty box has nothing to hold.
    box.add(Box{});
    CHECK_NEAR(box.surface_area(), 0.0, 0.0);

    box.add({{0, 2, 4}, {1, 4, 7}});
    CHECK(nearly_equal(box.low, {0, 2, 4}, 0.0));
    CHECK(nearly_equal(box.high, {1, 4, 7}, 0.0));
    CHECK(nearly_equal(box.center(), {0.5, 3, 5.5}, 1e-12));
    CHECK_NEAR(box.surface_area(), 22.0, 1e-12);

    box.add({{-1, 3, 5}, {0.5, 3.5, 9}});
    CHECK(nearly_equal(box.low, {-1, 2, 4}, 0.0));
    CHECK(nearly_equal(box.high, {1, 4, 9}, 0.0));
}

TEST_CASE("spawn_ray: a ray leaving a surface does not hit it again")
{
    const struct {
        Vec3 position;
        int count;
    } places[] = {
        {{0.7, -0.4, -4}, 100000},
        // Far out along each axis, where rounding moves a point by about 1e-9.
        {{3e7, 0, 0}, 10000},
        {{0, 3e7, 0}, 10000},
        {{0, 0, -3e7}, 10000},
    };
    for (const auto& [position, count] : places) {
        const Transform object_to_world = Transform::translate(position) * Transform::rotate_z(25) *
                                    Transform::rotate_x(40) * Transform::scale({1.5, 0.8, 0.6});
        const Sphere sphere(object_to_world);
        const Cylinder cylinder(object_to_world);
        const Quad quad(object_to_world);
        for (const Shape* shape : {static_cast<const Shape*>(&sphere),
                                   static_cast<const Shape*>(&cylinder),
                                   static_cast<const Shape*>(&quad)}) {
            const Departures departures = leave_surface(*shape, object_to_world, count);
            CHECK(departures.rays > count / 3);
            CHECK(departures.self_hits == 0);
        }
    }
}

TEST_CASE("spawn_ray: a ray going in starts on the inside")
{
    // Inside a sphere of radius r, a ray at an angle to the normal comes out
    // again after 2 r cos(angle).
    const Sphere sphere({0.3, -0.2, -4}, 1.5);
    Random random;
    int rays = 0;
    for (int i = 0; i < 1000; ++i) {
        const std::optional<Hit> hit =
            sphere.intersect({{0.3, -0.2, -4}, random.unit_vector()}, 0.0, 10.0);
        REQUIRE(hit.has_value());
        const Vec3 direction = random.unit_vector();
        const double cosine = -dot(direction, hit->geometric_normal);
        if (cosine < 0.05) {
            continue;
        }

        const std::optional<Hit> exit =
            sphere.intersect(spawn_ray(hit->point, hit->geometric_normal, direction), 0.0, 10.0);
        REQUIRE(exit.has_value());
        CHECK_NEAR(exit->t, 3.0 * cosine, 1e-6);
        ++rays;
    }
    CHECK(rays > 300);
}

TEST_CASE("spawn_ray: the direction is kept")
{
    const Ray ray = spawn_ray({1, 2, 3}, {0, 1, 0}, {0.6, -0.8, 0});
    CHECK(nearly_equal(ray.direction, {0.6, -0.8, 0}, 0.0));
    CHECK(nearly_equal(ray.origin, {1, 2, 3}, 1e-8));
    CHECK(ray.origin.y < 2.0);
}

TEST_CASE("scene: the nearest object wins in either order")
{
    for (const bool sphere_first : {true, false}) {
        const Scene scene = sphere_before_quad(sphere_first);
        const SceneObject& sphere = scene.objects()[sphere_first ? 0 : 1];

        const std::optional<Hit> hit = scene.closest_hit({{0, 0, 0}, {0, 0, 1}}, 0.0, 10.0);
        REQUIRE(hit.has_value());
        CHECK(hit->material == &sphere.material);
        CHECK(hit->shape == sphere.shape.get());
        CHECK_NEAR(hit->t, 2.0, 1e-12);
        CHECK_NEAR(hit->material->color.r, 1.0, 0.0);
    }
}

TEST_CASE("scene: hits outside the search range do not count")
{
    const Scene scene = sphere_before_quad(true);
    const Ray ray{{0, 0, 0}, {0, 0, 1}};
    CHECK(!scene.closest_hit(ray, 0.0, 1.5));

    // Past both sides of the sphere, only the quad is left.
    const std::optional<Hit> beyond = scene.closest_hit(ray, 4.5, 10.0);
    REQUIRE(beyond.has_value());
    CHECK(beyond->material == &scene.objects()[1].material);
    CHECK_NEAR(beyond->t, 5.0, 1e-12);
}

TEST_CASE("scene: an object that gives off light is a lamp")
{
    const Color emission{4, 2, 1};
    Scene scene;
    scene.add_object(std::make_unique<Sphere>(Vec3{1, 2, 3}, 0.5));
    scene.add_object(std::make_unique<Sphere>(Vec3{1, 2, 3}, 0.5), Material{.emission = emission});
    scene.add_area_light(Transform::translate({0, 5, 0}) * Transform::scale({2, 3, 1}), emission);
    REQUIRE(scene.lamps().size() == 2);

    // From every side a ball looks like a disk of area pi * 0.5^2.
    const Lamp& ball = scene.lamps()[0];
    CHECK(ball.object == 1);
    CHECK(nearly_equal(ball.center, {1, 2, 3}, 1e-6));
    CHECK(ball.radius >= 0.5);
    CHECK(nearly_equal(ball.intensity, emission * (0.25 * std::numbers::pi), 1e-9));

    // A panel of area 4 * 6 looks smaller from the side, and has no light behind it. Over all
    // directions that makes a quarter of its area.
    const Lamp& panel = scene.lamps()[1];
    CHECK(panel.object == 2);
    CHECK(nearly_equal(panel.center, {0, 5, 0}, 1e-6));
    CHECK(panel.radius >= std::sqrt(13.0));
    CHECK(nearly_equal(panel.intensity, emission * 6.0, 1e-9));

    // Half of this one is black, and a quarter of it is there only in part.
    scene.add_object(
        std::make_unique<Quad>(Transform{}),
        Material{.emission = emission,
                 .texture = std::make_shared<CheckerTexture>(Color{}, Color{1, 0.5, 0.25}, 4, 4),
                 .alpha_map = std::make_shared<CheckerTexture>(Color{0.5, 0, 0}, Color{1, 1, 1}, 2,
                                                               2)});
    REQUIRE(scene.lamps().size() == 3);
    CHECK(nearly_equal(scene.lamps()[2].intensity, Color{4, 1, 0.25} * (0.5 * 0.75), 1e-9));
}

TEST_CASE("scene: anything in the range blocks a ray")
{
    const Ray ray{{0, 0, 0}, {0, 0, 1}};
    CHECK(Scene{}.visibility(ray, 0.0, 10.0) == 1.0);

    // The ray meets the sphere at 2 and 4 and the square at 5.
    for (const bool sphere_first : {true, false}) {
        const Scene scene = sphere_before_quad(sphere_first);
        CHECK(scene.visibility(ray, 0.0, 10.0) == 0.0);
        CHECK(scene.visibility(ray, 0.0, 2.1) == 0.0);
        CHECK(scene.visibility(ray, 3.0, 4.5) == 0.0);
        CHECK(scene.visibility(ray, 4.5, 10.0) == 0.0);
        CHECK(scene.visibility(ray, 0.0, 2.0) == 1.0);  // Stops short of the sphere.
        CHECK(scene.visibility(ray, 2.0, 4.0) == 1.0);  // Within the sphere.
        CHECK(scene.visibility(ray, 4.0, 5.0) == 1.0);  // In the gap.
        CHECK(scene.visibility(ray, 5.0, 10.0) == 1.0);
        CHECK(scene.visibility({{0, 0, 0}, {0, 0, -1}}, 0.0, 10.0) == 1.0);  // Behind the ray.
    }
}

TEST_CASE("scene: a ray is blocked exactly when it has a closest hit")
{
    const Scene scene = sphere_before_quad(true);
    Random random;
    int blocked = 0;
    for (int i = 0; i < 2000; ++i) {
        const Vec3 origin = Vec3{0, 0, 3} + 4.0 * random.unit_vector();
        const Vec3 target = Vec3{0, 0, 3} + 1.5 * random.unit_vector();
        const Ray ray{origin, normalized(target - origin)};
        const double t_min = random.uniform(0, 4);
        const double t_max = t_min + random.uniform(0, 4);
        const bool is_blocked = scene.visibility(ray, t_min, t_max) == 0.0;
        CHECK(is_blocked == scene.closest_hit(ray, t_min, t_max).has_value());
        blocked += is_blocked ? 1 : 0;
    }
    CHECK(blocked > 200);
    CHECK(blocked < 1800);
}
