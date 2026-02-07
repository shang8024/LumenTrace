#include "support.h"

#include "render/integrator.h"
#include "scene/shape.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>
#include <optional>

using namespace lt;

namespace {

// Shades one point of a floor at the origin, seen from above. The normal is +y.
struct Probe {
    Scene scene;
    Material material;
    Hit hit{.t = 1.0,
            .point = {0, 0, 0},
            .geometric_normal = {0, 1, 0},
            .front_face = true,
            .shading_normal = {0, 1, 0}};
    Vec3 to_viewer{0, 1, 0};
    int light_samples = 16;
    SamplePattern pattern = SamplePattern::jittered;
    std::uint64_t seed = 1;

    Color color() const
    {
        Sampler sampler(pattern, seed);
        Hit shaded = hit;
        shaded.material = &material;
        return direct_lighting(scene, shaded, to_viewer, light_samples, sampler);
    }
};

// The direction at an angle from straight up, leaning toward +x.
Vec3 leaning(double degrees)
{
    const double radians = degrees * std::numbers::pi / 180.0;
    return {std::sin(radians), std::cos(radians), 0.0};
}

// Where a square lamp above the origin is, with its front down. Its sides go along x
// and z.
Transform lamp_above(double height, double half_side)
{
    return Transform::translate({0, height, 0}) * Transform::rotate_x(90) *
           Transform::scale(half_side);
}

void check_nearly_equal(Color actual, Color expected, double tolerance)
{
    CHECK_NEAR(actual.r, expected.r, tolerance);
    CHECK_NEAR(actual.g, expected.g, tolerance);
    CHECK_NEAR(actual.b, expected.b, tolerance);
}

}  // namespace

TEST_CASE("shading: without lamps only ambient light is left")
{
    Probe probe;
    probe.scene.ambient_light = {1.0, 0.5, 0.25};
    probe.material = {
        .color = {0.8, 0.6, 0.4}, .ambient = 0.5, .diffuse = 0.9, .specular = 0.9};
    CHECK_COLOR(probe.color(), 0.4, 0.15, 0.05);
}

TEST_CASE("shading: diffuse light depends on the angle and not on the distance")
{
    Probe probe;
    probe.material = {.color = {0.8, 0.6, 0.4}, .ambient = 0.0, .diffuse = 0.5};

    // Straight above, the surface returns colour x 0.5. At 60 degrees, half of that.
    for (const double distance : {0.5, 2.0, 100.0}) {
        probe.scene.point_lights = {{.position = distance * leaning(0)}};
        CHECK_COLOR(probe.color(), 0.4, 0.3, 0.2);
        probe.scene.point_lights = {{.position = distance * leaning(60)}};
        CHECK_COLOR(probe.color(), 0.2, 0.15, 0.1);
        probe.scene.point_lights = {{.position = distance * leaning(-60)}};
        CHECK_COLOR(probe.color(), 0.2, 0.15, 0.1);
    }

    // The viewer's place makes no difference.
    probe.to_viewer = leaning(80);
    CHECK_COLOR(probe.color(), 0.2, 0.15, 0.1);
}

TEST_CASE("shading: the lamp's position is relative to the point")
{
    Probe probe;
    probe.material = {.ambient = 0.0, .diffuse = 1.0};
    probe.hit.point = {10, 20, 30};
    probe.scene.point_lights = {{.position = Vec3{10, 20, 30} + 4.0 * leaning(60)}};
    CHECK_COLOR(probe.color(), 0.5, 0.5, 0.5);
}

TEST_CASE("shading: coloured light is filtered by the surface colour")
{
    Probe probe;
    probe.material = {.color = {1.0, 0.5, 0.2}, .ambient = 0.0, .diffuse = 1.0};
    probe.scene.point_lights = {{.position = {0, 3, 0}, .intensity = {0.2, 1.0, 2.0}}};
    CHECK_COLOR(probe.color(), 0.2, 0.5, 0.4);
}

TEST_CASE("shading: a texture colours all light but the highlight")
{
    Probe probe;
    probe.material = {
        .color = {0.8, 0.8, 0.8},
        .ambient = 0.5,
        .diffuse = 0.25,
        .specular = 0.1,
        .texture = std::make_shared<CheckerTexture>(Color{1, 0, 0}, Color{0, 0.5, 0}, 2, 1),
    };
    probe.scene.point_lights = {{.position = {0, 3, 0}}};
    probe.hit.uv = {0.25, 0.5};
    CHECK_COLOR(probe.color(), 0.4 + 0.2 + 0.1, 0.1, 0.1);
    probe.hit.uv = {0.75, 0.5};
    CHECK_COLOR(probe.color(), 0.1, 0.2 + 0.1 + 0.1, 0.1);
}

TEST_CASE("shading: ambient light and every lamp add up")
{
    Probe probe;
    probe.material = {.ambient = 0.25, .diffuse = 0.5};
    probe.scene.point_lights = {
        {.position = {0, 3, 0}, .intensity = {1.0, 0.0, 0.0}},
        {.position = 3.0 * leaning(60), .intensity = {1.0, 1.0, 0.0}},
    };
    CHECK_COLOR(probe.color(), 0.25 + 0.5 + 0.25, 0.25 + 0.25, 0.25);
}

TEST_CASE("shading: the highlight follows the mirror direction")
{
    Probe probe;
    probe.material = {.color = {0.1, 0.2, 0.3}, .ambient = 0.0, .specular = 0.4};
    probe.scene.point_lights = {{.position = 5.0 * leaning(-45), .intensity = {1.0, 0.5, 0.25}}};

    // Along the mirror direction it has the lamp's colour at full strength,
    // whatever the surface colour and however sharp it is.
    for (const double shininess : {1.0, 10.0, 200.0}) {
        probe.material.shininess = shininess;
        probe.to_viewer = leaning(45);
        CHECK_COLOR(probe.color(), 0.4, 0.2, 0.1);

        // 20 degrees to either side it falls to cos(20 degrees)^shininess.
        const double share = std::pow(std::cos(20.0 * std::numbers::pi / 180.0), shininess);
        probe.to_viewer = leaning(65);
        CHECK_COLOR(probe.color(), 0.4 * share, 0.2 * share, 0.1 * share);
        probe.to_viewer = leaning(25);
        CHECK_COLOR(probe.color(), 0.4 * share, 0.2 * share, 0.1 * share);
    }

    // More than 90 degrees away there is none.
    probe.material.shininess = 1.0;
    probe.to_viewer = leaning(-60);
    CHECK_COLOR(probe.color(), 0.0, 0.0, 0.0);
}

TEST_CASE("shading: a lamp behind the surface adds nothing")
{
    Probe probe;
    probe.scene.ambient_light = {0.1, 0.2, 0.3};
    probe.material = {.diffuse = 1.0, .specular = 1.0, .shininess = 2.0};
    probe.scene.point_lights = {{.position = {0, -3, 0}}};
    CHECK_COLOR(probe.color(), 0.1, 0.2, 0.3);

    // Five degrees below the horizon, seen from five degrees above it on the
    // other side. The mirror direction is close, and still there is no highlight.
    probe.scene.point_lights = {{.position = 3.0 * leaning(-95)}};
    probe.to_viewer = leaning(85);
    CHECK_COLOR(probe.color(), 0.1, 0.2, 0.3);

    // A lamp in the surface, or at the very point, does not light it either.
    for (const Vec3 position : {Vec3{2, 0, 0}, Vec3{0, 0, 0}}) {
        probe.scene.point_lights = {{.position = position}};
        CHECK_COLOR(probe.color(), 0.1, 0.2, 0.3);
    }
}

TEST_CASE("shading: the side the viewer sees is the side that is lit")
{
    // From below, the normal still points up.
    Probe probe;
    probe.hit.front_face = false;
    probe.to_viewer = {0, -1, 0};
    probe.material = {.ambient = 0.0, .diffuse = 0.5, .specular = 0.25};

    probe.scene.point_lights = {{.position = {0, -3, 0}}};
    CHECK_COLOR(probe.color(), 0.75, 0.75, 0.75);
    probe.scene.point_lights = {{.position = {0, 3, 0}}};
    CHECK_COLOR(probe.color(), 0.0, 0.0, 0.0);
}

TEST_CASE("shading: light falls the way the shading normal says")
{
    // The floor looks as if it leaned by 30 degrees. The lamp is 20 degrees from there,
    // and so is its mirror direction.
    Probe probe;
    probe.material = {.ambient = 0.1, .diffuse = 0.5, .specular = 0.25, .shininess = 50};
    probe.hit.shading_normal = leaning(30);
    const double expected = 0.1 + 0.5 * std::cos(20.0 * std::numbers::pi / 180.0) + 0.25;
    for (const double side : {1.0, -1.0}) {
        probe.hit.front_face = side > 0.0;
        probe.scene.point_lights = {{.position = 5.0 * side * leaning(50)}};
        probe.to_viewer = side * leaning(10);
        CHECK_COLOR(probe.color(), expected, expected, expected);
    }
}

TEST_CASE("shading: a shading normal that faces away from the viewer is used as it is")
{
    // The floor looks as if it leaned by 60 degrees, and the viewer is 100 degrees from
    // there. The lamp is 20 degrees from it, and the lamp's mirror direction 80 degrees
    // from the viewer.
    Probe probe;
    probe.material = {.ambient = 0.1, .diffuse = 0.5, .specular = 0.25, .shininess = 1};
    probe.hit.shading_normal = leaning(60);
    probe.to_viewer = leaning(-40);
    probe.scene.point_lights = {{.position = 5.0 * leaning(80)}};
    const double degree = std::numbers::pi / 180.0;
    const double expected = 0.1 + 0.5 * std::cos(20.0 * degree) + 0.25 * std::cos(80.0 * degree);
    CHECK_COLOR(probe.color(), expected, expected, expected);
}

TEST_CASE("shading: a lamp must be in front of both the surface and its shading normal")
{
    Probe probe;
    probe.material = {.ambient = 0.1, .diffuse = 0.5, .specular = 0.5, .shininess = 1};
    probe.hit.shading_normal = leaning(60);
    probe.scene.point_lights = {{.position = 5.0 * leaning(100)}};
    CHECK_COLOR(probe.color(), 0.1, 0.1, 0.1);
    probe.scene.point_lights = {{.position = 5.0 * leaning(-40)}};
    CHECK_COLOR(probe.color(), 0.1, 0.1, 0.1);

    // The floor does not keep light from itself, however far it seems to lean.
    probe.scene.add_object(std::make_unique<Quad>(Transform::rotate_x(-90)));
    probe.hit.shading_normal = leaning(95);
    probe.scene.point_lights = {{.position = 5.0 * leaning(40)}};
    CHECK(probe.color().r > 0.3);
}

TEST_CASE("shadow: something between the point and the lamp blocks the light")
{
    Probe probe;
    probe.material = {.ambient = 0.1, .diffuse = 0.5, .specular = 0.25};
    probe.scene.point_lights = {{.position = {0, 5, 0}}};
    CHECK_COLOR(probe.color(), 0.85, 0.85, 0.85);

    probe.scene.add_object(std::make_unique<Sphere>(Vec3{0, 2, 0}, 0.5));
    CHECK_COLOR(probe.color(), 0.1, 0.1, 0.1);  // Ambient light alone.

    // Another lamp, off to the side, still gets through.
    probe.scene.point_lights.push_back(
        {.position = 5.0 * leaning(60), .intensity = {1.0, 0.0, 0.0}});
    CHECK_COLOR(probe.color(), 0.1 + 0.25 + 0.25 * std::pow(0.5, 32.0), 0.1, 0.1);
}

TEST_CASE("shadow: something that lets light through takes the rest of it")
{
    // Each wall of the ball lets half of the light through.
    Probe probe;
    probe.material = {.ambient = 0.1, .diffuse = 0.5, .specular = 0.25};
    probe.scene.point_lights = {{.position = {0, 5, 0}}};
    probe.scene.add_object(
        std::make_unique<Sphere>(Vec3{0, 2, 0}, 0.5),
        Material{.alpha_map = std::make_shared<CheckerTexture>(Color{0.5, 0, 0}, Color{}, 1, 1)});
    const double expected = 0.1 + 0.25 * 0.75;
    CHECK_COLOR(probe.color(), expected, expected, expected);

    probe.scene.point_lights.clear();
    probe.scene.add_area_light(lamp_above(1000, 1));
    check_nearly_equal(probe.color(), {expected, expected, expected}, 1e-4);
}

TEST_CASE("shadow: things beyond the lamp or below the surface do not block it")
{
    Probe probe;
    probe.material = {.ambient = 0.1, .diffuse = 0.5};
    probe.scene.point_lights = {{.position = {0, 1.4, 0}}};
    probe.scene.add_object(std::make_unique<Sphere>(Vec3{0, 2, 0}, 0.5));
    probe.scene.add_object(std::make_unique<Sphere>(Vec3{0, -2, 0}, 0.5));
    CHECK_COLOR(probe.color(), 0.6, 0.6, 0.6);
}

TEST_CASE("shadow: a ball's shadow has the radius geometry predicts")
{
    // The lamp is H = 5 up and the ball's centre h = 2 up, with radius
    // r = 0.5. The light that grazes the ball reaches the floor at
    // H r / sqrt((H - h)^2 - r^2) = 0.845 from the middle.
    const double radius = 5.0 * 0.5 / std::sqrt(3.0 * 3.0 - 0.5 * 0.5);
    Probe probe;
    probe.material = {.ambient = 0.0, .diffuse = 1.0};
    probe.scene.point_lights = {{.position = {0, 5, 0}}};
    probe.scene.add_object(std::make_unique<Sphere>(Vec3{0, 2, 0}, 0.5));

    for (int degrees = 0; degrees < 360; degrees += 15) {
        const double angle = degrees * std::numbers::pi / 180.0;
        const Vec3 outward{std::cos(angle), 0.0, std::sin(angle)};
        probe.hit.point = (radius - 1e-6) * outward;
        CHECK_COLOR(probe.color(), 0.0, 0.0, 0.0);
        probe.hit.point = (radius + 1e-6) * outward;
        CHECK(probe.color().r > 0.9);
    }
}

TEST_CASE("shadow: a closed shape keeps out the light of a lamp outside it")
{
    // Every point of the inner wall, seen from the centre.
    Probe probe;
    probe.material = {.ambient = 0.1, .diffuse = 0.5, .specular = 0.5};
    probe.hit.front_face = false;
    probe.scene.add_object(std::make_unique<Sphere>(Vec3{0, 0, 0}, 1.0));
    probe.scene.point_lights = {{.position = {0.5, 3, 1}}};
    for (int degrees = 0; degrees < 360; degrees += 5) {
        probe.hit.geometric_normal = probe.hit.shading_normal = leaning(degrees);
        probe.hit.point = probe.hit.geometric_normal;
        probe.to_viewer = -probe.hit.geometric_normal;
        CHECK_COLOR(probe.color(), 0.1, 0.1, 0.1);
    }
}

TEST_CASE("shadow: the lit half of a ball is free of its own shadow")
{
    Probe probe;
    probe.material = {.ambient = 0.0, .diffuse = 1.0};
    probe.scene.add_object(std::make_unique<Sphere>(Vec3{0, 0, 0}, 1.0));
    probe.scene.point_lights = {{.position = {0, 1000, 0}}};
    for (int degrees = -89; degrees <= 89; ++degrees) {
        probe.hit.geometric_normal = probe.hit.shading_normal = leaning(degrees);
        probe.hit.point = probe.hit.geometric_normal;
        probe.to_viewer = probe.hit.geometric_normal;
        CHECK_NEAR(probe.color().r, std::cos(degrees * std::numbers::pi / 180.0), 2e-3);
    }
}

TEST_CASE("area light: with one sample it is a lamp at its centre")
{
    Probe probe;
    probe.material = {
        .color = {0.8, 0.6, 0.4}, .ambient = 0.1, .diffuse = 0.5, .specular = 0.2, .shininess = 3};
    probe.hit.point = {1, 0, 0.5};
    probe.scene.point_lights = {{.position = {0, 4, 0}, .intensity = {1.0, 0.5, 0.25}}};
    const Color expected = probe.color();

    probe.scene.point_lights.clear();
    probe.scene.add_area_light(lamp_above(4, 1), {1.0, 0.5, 0.25});
    probe.light_samples = 1;
    check_nearly_equal(probe.color(), expected, 1e-8);
}

TEST_CASE("area light: all of it lights a point")
{
    Probe probe;
    probe.scene.ambient_light = {0, 0, 0};
    probe.material = {.diffuse = 1.0};

    // A parallelogram. Its front faces down, though its z axis leans up.
    const Vec3 centre{0.5, 2, -0.5};
    const Vec3 across{0.8, 0.1, 0.4};
    const Vec3 along{-0.2, 0.3, 1.1};
    const Vec3 front = cross(across, along);
    probe.scene.add_area_light(
        Transform::from_axes(across, along, front + 3.0 * across + 3.0 * along, centre));
    probe.light_samples = 4096;

    for (const Vec3 point : {Vec3{0, 0, 0}, Vec3{3, 0, 1}, Vec3{-1, 0, -2}}) {
        // The diffuse light of a lamp at each point of it, on average.
        const int steps = 200;
        double expected = 0.0;
        for (int i = 0; i < steps; ++i) {
            for (int j = 0; j < steps; ++j) {
                const double x = (i + 0.5) * 2.0 / steps - 1.0;
                const double y = (j + 0.5) * 2.0 / steps - 1.0;
                expected += normalized(centre + x * across + y * along - point).y;
            }
        }
        expected /= steps * steps;

        probe.hit.point = point;
        check_nearly_equal(probe.color(), {expected, expected, expected}, 2e-4);
    }
}

TEST_CASE("area light: a round lamp lights a point with the part that faces it")
{
    Probe probe;
    probe.scene.ambient_light = {0, 0, 0};
    probe.material = {.diffuse = 1.0};
    probe.light_samples = 4096;
    const Material glowing{.emission = {1.0, 0.5, 0.25}};

    // A ball of radius 1 that is 1000 above shows the point just under half of itself.
    probe.scene.add_object(std::make_unique<Sphere>(Vec3{0, 1000, 0}, 1.0), glowing);
    check_nearly_equal(probe.color(), {0.4995, 0.24975, 0.124875}, 2e-3);

    // An upright can shows it the lower cap, which is 1/6 of its surface.
    probe.scene = {};
    probe.scene.ambient_light = {0, 0, 0};
    probe.scene.add_object(std::make_unique<Cylinder>(Transform::translate({0, 1000, 0})),
                           glowing);
    check_nearly_equal(probe.color(), {1.0 / 6.0, 0.5 / 6.0, 0.25 / 6.0}, 2e-3);
}

TEST_CASE("area light: it shines from its front")
{
    Probe probe;
    probe.material = {.ambient = 0.1, .diffuse = 0.5, .specular = 0.5};
    const Transform facing_down = lamp_above(1000, 1);
    const auto lit_by = [&](const Transform& object_to_world) {
        probe.scene = {};
        probe.scene.add_area_light(object_to_world);
        return probe.color();
    };
    check_nearly_equal(lit_by(facing_down), {1.1, 1.1, 1.1}, 1e-4);
    CHECK_COLOR(lit_by(facing_down * Transform::rotate_x(180)), 0.1, 0.1, 0.1);

    // A lamp that is turned over on the spot by a mirror still faces the same way.
    check_nearly_equal(lit_by(facing_down * Transform::scale({-1, 1, 1})), {1.1, 1.1, 1.1}, 1e-4);
}

TEST_CASE("area light: its light takes the colours of its picture")
{
    // The left half of the picture is red and the right half is green and blue.
    Probe probe;
    probe.material = {.ambient = 0.0, .diffuse = 1.0};
    probe.scene.add_area_light(
        lamp_above(1000, 1), {1.0, 0.5, 1.0},
        std::make_shared<CheckerTexture>(Color{1, 0, 0}, Color{0, 1, 0.5}, 2, 1));
    check_nearly_equal(probe.color(), {0.5, 0.25, 0.25}, 1e-5);

    // The left half is at -x. Cover it.
    probe.scene.add_object(std::make_unique<Quad>(
        Transform::translate({-50, 1, 0}) * Transform::rotate_x(90) * Transform::scale(50)));
    check_nearly_equal(probe.color(), {0.0, 0.25, 0.25}, 1e-5);
}

TEST_CASE("area light: a straight edge casts a shadow with a soft border")
{
    // The lamp is 100 up and 2 wide. A wall 1 up blocks everything on the left. A
    // point x from below the wall's edge sees the part of the lamp to the right of
    // -99 x, so light fades to shadow from x = 1 / 99 to x = -1 / 99.
    Probe probe;
    probe.material = {.ambient = 0.0, .diffuse = 1.0};
    probe.scene.add_area_light(lamp_above(100, 1));
    probe.scene.add_object(std::make_unique<Quad>(
        Transform::translate({-50, 1, 0}) * Transform::rotate_x(90) * Transform::scale(50)));
    probe.light_samples = 100;
    for (int step = -8; step <= 8; ++step) {
        probe.hit.point = {step * 0.2 / 99.0, 0, 0};
        const double share = std::clamp(0.5 + 0.1 * step, 0.0, 1.0);
        check_nearly_equal(probe.color(), {share, share, share}, 2e-4);
    }

    // With a grid of 4 columns, it fades in 4 steps.
    probe.light_samples = 16;
    probe.pattern = SamplePattern::grid;
    for (int step = -8; step <= 8; ++step) {
        probe.hit.point = {step * 0.1 / 99.0, 0, 0};
        double share = 0.0;
        for (const double column : {-0.75, -0.25, 0.25, 0.75}) {
            share += column > -0.1 * step ? 0.25 : 0.0;
        }
        check_nearly_equal(probe.color(), {share, share, share}, 2e-4);
    }
}

TEST_CASE("area light: a panel shows its colours on its front")
{
    Scene scene;
    scene.add_area_light(
        Transform::translate({0, 0, -2}), {0.5, 1.0, 1.5},
        std::make_shared<CheckerTexture>(Color{1, 1, 0}, Color{0, 1, 1}, 2, 1));
    REQUIRE(scene.objects().size() == 1);
    CHECK(scene.objects()[0].material.is_emissive());
    CHECK_COLOR(scene.objects()[0].material.emission, 0.5, 1.0, 1.5);

    // What a ray along the z axis sees.
    const auto seen = [&](double x, double z, double direction) {
        const std::optional<Hit> hit =
            scene.closest_hit({{x, 0, z}, {0, 0, direction}}, 0.0, 100.0);
        REQUIRE(hit.has_value());
        Sampler sampler(SamplePattern::jittered, 1);
        return direct_lighting(scene, *hit, {0, 0, -direction}, 16, sampler);
    };
    CHECK_COLOR(seen(-0.5, 0, -1), 0.5, 1.0, 0.0);
    CHECK_COLOR(seen(0.5, 0, -1), 0.0, 1.0, 1.5);
    CHECK_COLOR(seen(0.5, -4, 1), 0.0, 0.0, 0.0);

    // Other lamps do not show on it.
    scene.point_lights = {{.position = {0, 0, 5}}};
    CHECK_COLOR(seen(-0.5, 0, -1), 0.5, 1.0, 0.0);
}

TEST_CASE("area light: an object in the same place does not block it")
{
    Probe probe;
    probe.material = {.ambient = 0.0, .diffuse = 1.0};
    probe.light_samples = 25;
    for (const double height : {0.1, 1.0, 7.0, 300.0}) {
        for (const double degrees : {0.0, 10.0, 33.0}) {
            const Transform object_to_world =
                Transform::rotate_z(degrees) * lamp_above(height, 0.3 * height);
            for (const Vec3 point : {Vec3{0, 0, 0}, Vec3{0.3, 0, 0.1}, Vec3{90, 0, 200}}) {
                probe.hit.point = point;
                probe.scene = {};
                probe.scene.add_area_light(object_to_world);
                const Color alone = probe.color();
                CHECK(alone.r > 0.0);
                probe.scene.add_object(std::make_unique<Quad>(object_to_world));
                CHECK_COLOR(probe.color(), alone.r, alone.g, alone.b);
            }
        }
    }
}

TEST_CASE("area light: point lights and area lights add up")
{
    Probe probe;
    probe.material = {.ambient = 0.1, .diffuse = 0.5};
    probe.scene.point_lights = {{.position = {0, 5, 0}, .intensity = {1, 0, 0}}};
    probe.scene.add_area_light(lamp_above(1000, 1), {0, 1, 0});

    // Off to the side, so that the back of the lamp below is not in the way.
    probe.scene.add_area_light(Transform::translate({5, 0, 0}) * lamp_above(2000, 1), {0, 0.5, 1});
    check_nearly_equal(probe.color(), {0.6, 0.85, 0.6}, 1e-5);
}
