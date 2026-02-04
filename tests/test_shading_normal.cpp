#include "support.h"

#include "core/optics.h"
#include "render/integrator.h"
#include "scene/shape.h"
#include "scene/texture.h"

#include <cmath>
#include <memory>
#include <numbers>
#include <optional>

using namespace lt;
using test::nearly_equal;

namespace {

// The plane z = 0, with a shading normal that is not its own.
class SlantedPlane final : public Shape {
public:
    explicit SlantedPlane(Vec3 shading_normal, const Transform& object_to_world = {})
        : Shape(object_to_world), shading_normal_(shading_normal)
    {
    }

protected:
    std::optional<Crossing> find_local_crossing(const Ray& ray, double t_min,
                                                double t_max) const override
    {
        const double t = -ray.origin.z / ray.direction.z;
        return t > t_min && t < t_max ? std::optional{Crossing{.t = t}} : std::nullopt;
    }

    LocalSurface local_surface_at(Vec3, int) const override
    {
        return {.geometric_normal = {0, 0, 1},
                .uv = {},
                .tangent_u = {1, 0, 0},
                .tangent_v = {0, 1, 0},
                .shading_normal = shading_normal_};
    }

    double local_reach(Vec3) const override { return infinity; }

private:
    Vec3 shading_normal_;
};

// The direction at an angle from +z, leaning toward +x.
Vec3 leaning(double degrees)
{
    const double radians = degrees * std::numbers::pi / 180.0;
    return {std::sin(radians), 0.0, std::cos(radians)};
}

// Where a ray that comes from a direction meets the plane.
Hit hit_from(const Shape& plane, Vec3 direction)
{
    const std::optional<Hit> hit = plane.intersect({9.0 * direction, -direction}, 0.0, 10.0);
    REQUIRE(hit.has_value());
    return *hit;
}

const Ray down{{0, 0, 9}, {0, 0, -1}};
const Ray up{{0, 0, -9}, {0, 0, 1}};

}  // namespace

TEST_CASE("shading normal: it moves to world space as normals do")
{
    const Transform object_to_world = Transform::rotate_x(-90) * Transform::scale({1, 1, 0.5});
    const Hit hit = hit_from(SlantedPlane({3, 0, 4}, object_to_world), {0, 1, 0});
    CHECK(nearly_equal(hit.geometric_normal, {0, 1, 0}, 1e-15));
    CHECK(nearly_equal(hit.shading_normal, normalized({3, 8, 0}), 1e-15));
}

TEST_CASE("shading normal: where the ray comes from does not change it")
{
    // Also from -85 and 95 degrees, where the surface and the normal show different sides.
    const SlantedPlane plane(leaning(40));
    for (const double from : {-85.0, -40.0, 0.0, 80.0, 95.0, 140.0, 180.0, 220.0}) {
        const Hit hit = hit_from(plane, leaning(from));
        CHECK(nearly_equal(hit.shading_normal, leaning(40), 1e-15));
        CHECK(hit.front_face == (leaning(from).z > 0.0));
    }
}

TEST_CASE("shading normal: a normal map turns it further")
{
    // By 20 degrees to where u grows, which is +x here.
    const Vec3 in_map = leaning(20);
    const Color color{0.5 * (in_map.x + 1.0), 0.5, 0.5 * (in_map.z + 1.0)};
    const Material material{.normal_map = std::make_shared<CheckerTexture>(color, Color{}, 1, 1)};
    Scene scene;
    scene.add_object(std::make_unique<SlantedPlane>(leaning(30)), material);
    const std::optional<Hit> hit = scene.closest_hit(down, 0.0, 10.0);
    REQUIRE(hit.has_value());
    CHECK(nearly_equal(hit->shading_normal, leaning(50), 1e-15));

    // Not if it points to where u grows already.
    Scene odd_scene;
    odd_scene.add_object(std::make_unique<SlantedPlane>(Vec3{1, 0, 0}), material);
    const std::optional<Hit> odd_hit =
        odd_scene.closest_hit({9.0 * leaning(45), -leaning(45)}, 0.0, 10.0);
    REQUIRE(odd_hit.has_value());
    CHECK(nearly_equal(odd_hit->shading_normal, {1, 0, 0}, 0.0));
}

TEST_CASE("shading normal: the normals integrator shows it")
{
    Scene scene;
    scene.add_object(std::make_unique<SlantedPlane>(Vec3{0.6, 0, 0.8}));
    CHECK_COLOR(test::seen(NormalIntegrator{}, scene, down), 0.8, 0.5, 0.9);
}

TEST_CASE("shading normal: a mirror shows things as if it leaned")
{
    // It seems to lean by 20 degrees, so light that meets it head on turns by 40.
    Scene scene;
    scene.add_object(std::make_unique<SlantedPlane>(leaning(20)), Material{.reflectivity = 1.0});
    scene.add_object(std::make_unique<Sphere>(5.0 * leaning(40), 0.1),
                     Material{.color = {0, 1, 0}});
    scene.add_object(std::make_unique<Sphere>(-5.0 * leaning(40), 0.1),
                     Material{.color = {0, 0, 1}});
    CHECK_COLOR(test::seen(WhittedIntegrator{1}, scene, down), 0, 1, 0);
    CHECK_COLOR(test::seen(WhittedIntegrator{1}, scene, up), 0, 0, 1);
}

TEST_CASE("shading normal: a mirror does not show what is behind it")
{
    // Light would turn by 120 degrees, and go on behind the mirror.
    Scene scene;
    scene.add_object(std::make_unique<SlantedPlane>(leaning(60)), Material{.reflectivity = 1.0});
    scene.add_object(std::make_unique<Sphere>(5.0 * leaning(120), 1.0),
                     Material{.color = {1, 0, 0}});
    scene.add_object(std::make_unique<Sphere>(Vec3{9, 0, 0}, 1.0), Material{.color = {0, 1, 0}});
    CHECK_COLOR(test::seen(WhittedIntegrator{1}, scene, down), 0, 1, 0);
}

TEST_CASE("shading normal: glass bends light as if it leaned")
{
    // The glass is below the plane.
    const Vec3 bent = refract(down.direction, leaning(50), 1.0 / 1.5).value();
    const double passed = 1.0 - fresnel_reflectance(leaning(50).z, 1.0 / 1.5);
    Scene scene;
    scene.add_object(std::make_unique<SlantedPlane>(leaning(50)), Material{.transparency = 1.0});
    scene.add_object(std::make_unique<Sphere>(5.0 * bent, 0.1), Material{.color = {0, 1, 0}});
    CHECK_COLOR(test::seen(WhittedIntegrator{1}, scene, down), 0, passed, 0);
}

TEST_CASE("shading normal: glass turns one that faces away back to the ray")
{
    // The ray meets the front of the plane, 100 degrees from the shading normal. The glass
    // treats it as light that just grazes it. Nearly all of it is reflected, along the
    // plane, and the rest is bent as far as light can be.
    const Vec3 from = leaning(-60);
    const Vec3 turned = clamp_to_hemisphere(leaning(40), from);
    const Vec3 bent = refract(-from, turned, 1.0 / 1.5).value();
    const double reflected = fresnel_reflectance(dot(from, turned), 1.0 / 1.5);
    CHECK(reflected > 0.99);
    CHECK(reflected < 1.0);

    Scene scene;
    scene.add_object(std::make_unique<SlantedPlane>(leaning(40)), Material{.transparency = 1.0});
    scene.add_object(std::make_unique<Sphere>(5.0 * bent, 0.1), Material{.color = {0, 1, 0}});
    scene.add_object(std::make_unique<Sphere>(Vec3{9, 0, 0}, 1.0), Material{.color = {0, 0, 1}});
    const Ray ray{9.0 * from, -from};
    CHECK_COLOR(test::seen(WhittedIntegrator{1}, scene, ray), 0, 1.0 - reflected, reflected);
}

TEST_CASE("shading normal: light that leaves glass does not turn back into it")
{
    // Light meets the surface from below, 25 degrees from the shading normal. It would
    // leave at 39 degrees from it, and so go on below.
    Scene scene;
    scene.add_object(std::make_unique<SlantedPlane>(leaning(60)), Material{.transparency = 1.0});
    const Vec3 wrong = -refract(leaning(85), -leaning(60), 1.5).value();
    CHECK(wrong.z > 0.1);
    scene.add_object(std::make_unique<Sphere>(-9.0 * wrong, 0.1), Material{.color = {1, 0, 0}});
    scene.add_object(std::make_unique<Sphere>(Vec3{9, 0, 0}, 1.0), Material{.color = {0, 1, 0}});

    const double passed = 1.0 - fresnel_reflectance(dot(leaning(85), leaning(60)), 1.5);
    const Ray ray{-3.0 * leaning(85), leaning(85)};
    CHECK_COLOR(test::seen(WhittedIntegrator{1}, scene, ray), 0, passed, 0);
}
