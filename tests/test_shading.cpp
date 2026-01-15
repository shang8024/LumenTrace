#include "support.h"

#include "render/shading.h"

#include <cmath>
#include <numbers>

using namespace lt;

namespace {

// Shades one point of a floor at the origin, seen from above. The normal is +y.
struct Probe {
    Scene scene;
    SceneObject object;
    Hit hit{.t = 1.0, .point = {0, 0, 0}, .normal = {0, 1, 0}, .front_face = true};
    Vec3 to_viewer{0, 1, 0};

    Color color() const { return direct_lighting(scene, {hit, &object}, to_viewer); }
};

// The direction at an angle from straight up, leaning toward +x.
Vec3 leaning(double degrees)
{
    const double radians = degrees * std::numbers::pi / 180.0;
    return {std::sin(radians), std::cos(radians), 0.0};
}

}  // namespace

TEST_CASE("shading: without lamps only ambient light is left")
{
    Probe probe;
    probe.scene.ambient_light = {1.0, 0.5, 0.25};
    probe.object.material = {
        .color = {0.8, 0.6, 0.4}, .ambient = 0.5, .diffuse = 0.9, .specular = 0.9};
    CHECK_COLOR(probe.color(), 0.4, 0.15, 0.05);
}

TEST_CASE("shading: diffuse light depends on the angle and not on the distance")
{
    Probe probe;
    probe.object.material = {.color = {0.8, 0.6, 0.4}, .ambient = 0.0, .diffuse = 0.5};

    // Straight above, the surface returns colour x 0.5. At 60 degrees, half of that.
    for (const double distance : {0.5, 2.0, 100.0}) {
        probe.scene.lights = {{.position = distance * leaning(0)}};
        CHECK_COLOR(probe.color(), 0.4, 0.3, 0.2);
        probe.scene.lights = {{.position = distance * leaning(60)}};
        CHECK_COLOR(probe.color(), 0.2, 0.15, 0.1);
        probe.scene.lights = {{.position = distance * leaning(-60)}};
        CHECK_COLOR(probe.color(), 0.2, 0.15, 0.1);
    }

    // The viewer's place makes no difference.
    probe.to_viewer = leaning(80);
    CHECK_COLOR(probe.color(), 0.2, 0.15, 0.1);
}

TEST_CASE("shading: the lamp's position is relative to the point")
{
    Probe probe;
    probe.object.material = {.ambient = 0.0, .diffuse = 1.0};
    probe.hit.point = {10, 20, 30};
    probe.scene.lights = {{.position = Vec3{10, 20, 30} + 4.0 * leaning(60)}};
    CHECK_COLOR(probe.color(), 0.5, 0.5, 0.5);
}

TEST_CASE("shading: coloured light is filtered by the surface colour")
{
    Probe probe;
    probe.object.material = {.color = {1.0, 0.5, 0.2}, .ambient = 0.0, .diffuse = 1.0};
    probe.scene.lights = {{.position = {0, 3, 0}, .intensity = {0.2, 1.0, 2.0}}};
    CHECK_COLOR(probe.color(), 0.2, 0.5, 0.4);
}

TEST_CASE("shading: ambient light and every lamp add up")
{
    Probe probe;
    probe.object.material = {.ambient = 0.25, .diffuse = 0.5};
    probe.scene.lights = {
        {.position = {0, 3, 0}, .intensity = {1.0, 0.0, 0.0}},
        {.position = 3.0 * leaning(60), .intensity = {1.0, 1.0, 0.0}},
    };
    CHECK_COLOR(probe.color(), 0.25 + 0.5 + 0.25, 0.25 + 0.25, 0.25);
}

TEST_CASE("shading: the highlight follows the mirror direction")
{
    Probe probe;
    probe.object.material = {.color = {0.1, 0.2, 0.3}, .ambient = 0.0, .specular = 0.4};
    probe.scene.lights = {{.position = 5.0 * leaning(-45), .intensity = {1.0, 0.5, 0.25}}};

    // Along the mirror direction it has the lamp's colour at full strength,
    // whatever the surface colour and however sharp it is.
    for (const double shininess : {1.0, 10.0, 200.0}) {
        probe.object.material.shininess = shininess;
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
    probe.object.material.shininess = 1.0;
    probe.to_viewer = leaning(-60);
    CHECK_COLOR(probe.color(), 0.0, 0.0, 0.0);
}

TEST_CASE("shading: a lamp behind the surface adds nothing")
{
    Probe probe;
    probe.scene.ambient_light = {0.1, 0.2, 0.3};
    probe.object.material = {.diffuse = 1.0, .specular = 1.0, .shininess = 2.0};
    probe.scene.lights = {{.position = {0, -3, 0}}};
    CHECK_COLOR(probe.color(), 0.1, 0.2, 0.3);

    // Five degrees below the horizon, seen from five degrees above it on the
    // other side. The mirror direction is close, and still there is no highlight.
    probe.scene.lights = {{.position = 3.0 * leaning(-95)}};
    probe.to_viewer = leaning(85);
    CHECK_COLOR(probe.color(), 0.1, 0.2, 0.3);

    // A lamp in the surface, or at the very point, does not light it either.
    for (const Vec3 position : {Vec3{2, 0, 0}, Vec3{0, 0, 0}}) {
        probe.scene.lights = {{.position = position}};
        CHECK_COLOR(probe.color(), 0.1, 0.2, 0.3);
    }
}

TEST_CASE("shading: the side the viewer sees is the side that is lit")
{
    // From below, the normal still points up.
    Probe probe;
    probe.hit.front_face = false;
    probe.to_viewer = {0, -1, 0};
    probe.object.material = {.ambient = 0.0, .diffuse = 0.5, .specular = 0.25};

    probe.scene.lights = {{.position = {0, -3, 0}}};
    CHECK_COLOR(probe.color(), 0.75, 0.75, 0.75);
    probe.scene.lights = {{.position = {0, 3, 0}}};
    CHECK_COLOR(probe.color(), 0.0, 0.0, 0.0);
}
