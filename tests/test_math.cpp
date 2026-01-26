#include "support.h"

#include "core/optics.h"
#include "core/ray.h"
#include "core/transform.h"
#include "core/vec.h"

#include <cmath>
#include <limits>
#include <stdexcept>

using namespace lt;
using test::nearly_equal;

namespace {

// Translation, rotation, uneven scale and shear together.
Transform skewed_placement()
{
    return Transform::translate({4, -2, 7}) * Transform::rotate_y(35) *
           Transform::from_axes({2, 0, 0}, {0.5, 1, 0}, {0, 0.25, 3});
}

}  // namespace

TEST_CASE("vec3: the cross product is right-handed")
{
    CHECK(nearly_equal(cross({1, 0, 0}, {0, 1, 0}), {0, 0, 1}, 0.0));
    CHECK(nearly_equal(cross({0, 1, 0}, {0, 0, 1}), {1, 0, 0}, 0.0));
}

TEST_CASE("vec3: normalized keeps the direction and gives unit length")
{
    const Vec3 unit = normalized({3, 0, -4});
    CHECK(nearly_equal(unit, {0.6, 0, -0.8}, 1e-15));
    CHECK_NEAR(length(unit), 1.0, 1e-15);
}

TEST_CASE("vec3: a mirror turns back only the part along its normal")
{
    CHECK(nearly_equal(reflect({3, -4, 5}, {0, 1, 0}), {3, 4, 5}, 0.0));
    CHECK(nearly_equal(reflect({3, -4, 5}, {0, -1, 0}), {3, 4, 5}, 0.0));
    CHECK(nearly_equal(reflect({3, 0, 5}, {0, 1, 0}), {3, 0, 5}, 0.0));

    // d - 2 (d . n) n with n = (1, 2, 2) / 3 and d . n = 5 / 3.
    const Vec3 tilted = reflect({3, -4, 5}, {1.0 / 3, 2.0 / 3, 2.0 / 3});
    CHECK(nearly_equal(tilted, {17.0 / 9, -56.0 / 9, 25.0 / 9}, 1e-14));
}

TEST_CASE("vec3: a direction is turned to one side of a surface if it goes to the other")
{
    const Vec3 up{0, 1, 0};
    CHECK(nearly_equal(clamp_to_hemisphere({0.6, 0.8, 0}, up), {0.6, 0.8, 0}, 0.0));
    CHECK(nearly_equal(clamp_to_hemisphere({0.6, 1e-5, 0.8}, up), {0.6, 1e-5, 0.8}, 0.0));

    for (const Vec3 below : {Vec3{0.6, -0.8, 0}, Vec3{1, 0, 0}, Vec3{1, -1e-12, 0}}) {
        const Vec3 turned = clamp_to_hemisphere(below, up);
        CHECK_NEAR(length(turned), 1.0, 1e-15);
        CHECK(turned.y > 0.0);
        CHECK(turned.y < 0.01);
        CHECK(turned.x > 0.9);
    }
    CHECK(clamp_to_hemisphere({0, -1, 0}, up).y > 0.0);
}

TEST_CASE("vec3: a turn that takes +z to an axis keeps lengths and angles")
{
    const Vec3 a{0.3, -1.2, 0.5};
    const Vec3 b{-2.0, 0.4, 1.5};
    for (const Vec3 axis : {Vec3{0, 0, 1}, Vec3{0, 0, -1}, Vec3{1, 0, 0}, Vec3{0, -1, 0},
                            normalized(Vec3{1, 2, 3}), normalized(Vec3{-4, 1, -1e-9}),
                            normalized(Vec3{1e-9, -1e-9, -1})}) {
        CHECK(nearly_equal(rotate_z_to(axis, {0, 0, 1}), axis, 1e-15));

        const Vec3 turned_a = rotate_z_to(axis, a);
        const Vec3 turned_b = rotate_z_to(axis, b);
        CHECK_NEAR(length(turned_a), length(a), 1e-14);
        CHECK_NEAR(dot(turned_a, turned_b), dot(a, b), 1e-14);

        // It is a turn and not a mirror image: what was right-handed still is.
        CHECK(nearly_equal(cross(rotate_z_to(axis, {1, 0, 0}), rotate_z_to(axis, {0, 1, 0})),
                           axis, 1e-14));
    }

    // Nothing moves if the axis is +z already.
    CHECK(nearly_equal(rotate_z_to({0, 0, 1}, a), a, 0.0));
}

TEST_CASE("color: light is filtered one channel at a time")
{
    const Color filtered = Color{1.0, 0.5, 0.25} * Color{0.5, 0.5, 2.0};
    CHECK_NEAR(filtered.r, 0.5, 0.0);
    CHECK_NEAR(filtered.g, 0.25, 0.0);
    CHECK_NEAR(filtered.b, 0.5, 0.0);

    const Color doubled = 2.0 * filtered;
    CHECK_NEAR(doubled.r, 1.0, 0.0);
    CHECK_NEAR(doubled.g, 0.5, 0.0);
    CHECK_NEAR(doubled.b, 1.0, 0.0);
}

TEST_CASE("color: light from two sources adds up in each channel")
{
    Color sum = Color{1.0, 0.5, 0.25} + Color{0.25, 0.5, 0.125};
    CHECK_NEAR(sum.r, 1.25, 0.0);
    CHECK_NEAR(sum.g, 1.0, 0.0);
    CHECK_NEAR(sum.b, 0.375, 0.0);

    sum += Color{1.0, 2.0, 4.0};
    CHECK_NEAR(sum.r, 2.25, 0.0);
    CHECK_NEAR(sum.g, 3.0, 0.0);
    CHECK_NEAR(sum.b, 4.375, 0.0);
}

TEST_CASE("color: r, g and b are other names for x, y and z")
{
    Color color{0.25, 0.5, 0.75};
    CHECK(color.r == 0.25 && color.g == 0.5 && color.b == 0.75);

    color.g = 1.0;
    CHECK(color.y == 1.0);
    color.z = 0.0;
    CHECK(color.b == 0.0);
}

TEST_CASE("transform: the default is the identity")
{
    const Transform identity;
    CHECK(nearly_equal(identity.point_to_world({1, 2, 3}), {1, 2, 3}, 0.0));
    CHECK(nearly_equal(identity.point_to_local({1, 2, 3}), {1, 2, 3}, 0.0));
    CHECK(nearly_equal(identity.normal_to_world({1, 2, 3}), {1, 2, 3}, 0.0));
}

TEST_CASE("transform: outer * inner applies inner first")
{
    const Transform scale_then_move = Transform::translate({1, 0, 0}) * Transform::scale(2.0);
    CHECK(nearly_equal(scale_then_move.point_to_world({1, 1, 1}), {3, 2, 2}, 1e-15));

    const Transform move_then_scale = Transform::scale(2.0) * Transform::translate({1, 0, 0});
    CHECK(nearly_equal(move_then_scale.point_to_world({1, 1, 1}), {4, 2, 2}, 1e-15));

    // Stretching along x and then turning is not turning and then stretching.
    const Transform stretch_then_turn = Transform::rotate_z(90) * Transform::scale({2, 1, 1});
    CHECK(nearly_equal(stretch_then_turn.point_to_world({1, 0, 0}), {0, 2, 0}, 1e-15));
}

TEST_CASE("transform: rotations turn counter-clockwise about their axis")
{
    CHECK(nearly_equal(Transform::rotate_x(90).point_to_world({0, 1, 0}), {0, 0, 1}, 1e-15));
    CHECK(nearly_equal(Transform::rotate_y(90).point_to_world({0, 0, 1}), {1, 0, 0}, 1e-15));
    CHECK(nearly_equal(Transform::rotate_z(90).point_to_world({1, 0, 0}), {0, 1, 0}, 1e-15));
}

TEST_CASE("transform: from_axes sends each unit axis to the given vector")
{
    const Transform placed = Transform::from_axes({2, 0, 0}, {0.5, 1, 0}, {0, 0.25, 3}, {1, 1, 1});
    CHECK(nearly_equal(placed.point_to_world({0, 0, 0}), {1, 1, 1}, 0.0));
    CHECK(nearly_equal(placed.point_to_world({1, 0, 0}), {3, 1, 1}, 1e-15));
    CHECK(nearly_equal(placed.point_to_world({0, 1, 0}), {1.5, 2, 1}, 1e-15));
    CHECK(nearly_equal(placed.point_to_world({0, 0, 1}), {1, 1.25, 4}, 1e-15));
}

TEST_CASE("transform: point_to_local undoes point_to_world")
{
    const Transform placed = skewed_placement();
    for (const Vec3 point : {Vec3{0, 0, 0}, Vec3{1, 2, 3}, Vec3{-5, 0.5, 9}}) {
        CHECK(nearly_equal(placed.point_to_local(placed.point_to_world(point)), point, 1e-12));
    }
}

TEST_CASE("transform: the way from one point to another has no position")
{
    const Transform placed = skewed_placement();
    const Vec3 a{1, 2, 3};
    const Vec3 b{-5, 0.5, 9};
    CHECK(nearly_equal(placed.vector_to_world(b - a),
                       placed.point_to_world(b) - placed.point_to_world(a), 1e-12));
}

TEST_CASE("transform: a ray keeps its t in object space")
{
    const Transform placed = skewed_placement();
    const Ray world{{1, 2, 3}, {0.5, -1, 2}};
    const Ray local = placed.ray_to_local(world);
    for (const double t : {0.0, 0.75, 4.0}) {
        CHECK(nearly_equal(placed.point_to_world(local.at(t)), world.at(t), 1e-12));
    }
}

TEST_CASE("transform: normals stay perpendicular to a sheared surface")
{
    const Transform placed = Transform::from_axes({2, 0, 0}, {0.5, 1, 0}, {0, 0.25, 3}, {1, 1, 1});

    // Two directions in an object-space plane, and that plane's normal.
    const Vec3 a{1, 2, 0.5};
    const Vec3 b{-1, 0, 2};
    const Vec3 normal = cross(a, b);

    const Vec3 origin = placed.point_to_world({0, 0, 0});
    const Vec3 world_a = placed.point_to_world(a) - origin;
    const Vec3 world_b = placed.point_to_world(b) - origin;
    const Vec3 world_normal = placed.normal_to_world(normal);
    CHECK_NEAR(dot(world_normal, world_a), 0.0, 1e-12);
    CHECK_NEAR(dot(world_normal, world_b), 0.0, 1e-12);

    // Moving the normal the way a direction moves does not work.
    const Vec3 moved_like_a_direction = placed.point_to_world(normal) - origin;
    CHECK(std::abs(dot(moved_like_a_direction, world_a)) > 1.0);
}

TEST_CASE("transform: a normal goes back to object space")
{
    const Transform placed = Transform::translate({5, 0, -3}) * Transform::rotate_y(30) *
                             Transform::from_axes({1, 0, 0}, {0.7, 1, 0}, {0, 0.2, 3});
    for (const Vec3 normal : {Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{0.3, -2, 5}}) {
        CHECK(nearly_equal(placed.normal_to_local(placed.normal_to_world(normal)), normal, 1e-12));
        CHECK(nearly_equal(placed.normal_to_world(placed.normal_to_local(normal)), normal, 1e-12));
    }

    // A stretch along x turns the normals of a surface away from x, and going back turns
    // them toward it again.
    const Transform stretch = Transform::scale({4, 1, 1});
    CHECK(nearly_equal(stretch.normal_to_world({1, 1, 0}), {0.25, 1, 0}, 1e-15));
    CHECK(nearly_equal(stretch.normal_to_local({0.25, 1, 0}), {1, 1, 0}, 1e-15));
}

TEST_CASE("transform: maps that cannot be inverted are rejected")
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    CHECK_THROWS_AS(Transform::from_axes({1, 0, 0}, {1, 0, 0}, {0, 0, 1}), std::invalid_argument);
    // Almost parallel axes are no better than parallel ones.
    CHECK_THROWS_AS(Transform::from_axes({1, 0, 0}, {1, 1e-300, 0}, {0, 0, 1}),
                    std::invalid_argument);
    CHECK_THROWS_AS(Transform::scale(0.0), std::invalid_argument);
    CHECK_THROWS_AS(Transform::scale(nan), std::invalid_argument);
    CHECK_THROWS_AS(Transform::translate({nan, 0, 0}), std::invalid_argument);
}

TEST_CASE("transform: a tiny map with a good shape is accepted")
{
    // The test for invertibility looks at the shape, not at the size.
    const Transform tiny = Transform::scale(1e-6);
    CHECK(nearly_equal(tiny.point_to_local({1e-6, 0, 0}), {1, 0, 0}, 1e-9));
}
