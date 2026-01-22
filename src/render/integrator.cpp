#include "render/integrator.h"

#include "math/optics.h"
#include "render/shading.h"

#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>

namespace lt {
namespace {

constexpr std::array<std::string_view, 4> names{"ambient", "normals", "phong", "whitted"};
constexpr double infinity = std::numeric_limits<double>::infinity();

Color trace(const Scene& scene, const Ray& ray, int bounces_left, Rng& rng);

// What a ray sees where it hits a surface.
Color seen_at(const Scene& scene, const Ray& ray, const SceneHit& scene_hit, int bounces_left,
              Rng& rng)
{
    const Color shaded = direct_lighting(scene, scene_hit, -ray.direction, rng);
    const Material& material = scene_hit.object->material;
    const double glass = material.transparency;
    double mirror = material.reflectivity;
    if ((mirror == 0.0 && glass == 0.0) || bounces_left == 0) {
        return shaded;
    }

    const Hit& hit = scene_hit.hit;
    const auto seen_in = [&](Vec3 direction) {
        return trace(scene, spawn_ray(hit.point, hit.normal, direction), bounces_left - 1, rng);
    };

    Color total = shaded * (1.0 - mirror - glass);
    if (glass > 0.0) {
        const Vec3 normal = hit.front_face ? hit.normal : -hit.normal;
        const double ratio = hit.front_face ? 1.0 / material.ior : material.ior;
        const double reflected = fresnel_reflectance(-dot(ray.direction, normal), ratio);
        if (const std::optional<Vec3> onward = refract(ray.direction, normal, ratio)) {
            total += seen_in(*onward) * (glass * (1.0 - reflected));
        }
        mirror += glass * reflected;
    }
    if (mirror > 0.0) {
        total += seen_in(reflect(ray.direction, hit.normal)) * mirror;
    }
    return total;
}

// The share of light that gets through some thickness of glass, by Beer's law.
Color share_through(Color glass, double thickness)
{
    return {std::pow(glass.r, thickness), std::pow(glass.g, thickness),
            std::pow(glass.b, thickness)};
}

// What a ray sees. It can still go on from bounces_left mirrors and glass
// surfaces.
Color trace(const Scene& scene, const Ray& ray, int bounces_left, Rng& rng)
{
    const std::optional<SceneHit> hit = scene.closest_hit(ray, 0.0, infinity);
    if (!hit) {
        return scene.background;
    }

    // A ray that hits glass from the inside has come through the glass.
    const Color seen = seen_at(scene, ray, *hit, bounces_left, rng);
    const Material& material = hit->object->material;
    const bool through_glass = material.transparency > 0.0 && !hit->hit.front_face;
    return through_glass ? seen * share_through(material.color, hit->hit.t) : seen;
}

}  // namespace

Color AmbientIntegrator::radiance(const Scene& scene, const Ray& ray, Rng&) const
{
    const std::optional<SceneHit> hit = scene.closest_hit(ray, 0.0, infinity);
    if (!hit) {
        return scene.background;
    }

    return ambient_lighting(scene, *hit);
}

Color NormalIntegrator::radiance(const Scene& scene, const Ray& ray, Rng&) const
{
    const std::optional<SceneHit> hit = scene.closest_hit(ray, 0.0, infinity);
    if (!hit) {
        return scene.background;
    }

    const Vec3 normal = hit->hit.normal;
    return {0.5 * (normal.x + 1.0), 0.5 * (normal.y + 1.0), 0.5 * (normal.z + 1.0)};
}

Color PhongIntegrator::radiance(const Scene& scene, const Ray& ray, Rng& rng) const
{
    const std::optional<SceneHit> hit = scene.closest_hit(ray, 0.0, infinity);
    if (!hit) {
        return scene.background;
    }

    return direct_lighting(scene, *hit, -ray.direction, rng);
}

WhittedIntegrator::WhittedIntegrator(int max_depth)
    : max_depth_(max_depth)
{
    if (max_depth < 0) {
        throw std::invalid_argument("The mirror depth must not be negative");
    }
}

Color WhittedIntegrator::radiance(const Scene& scene, const Ray& ray, Rng& rng) const
{
    return trace(scene, ray, max_depth_, rng);
}

std::span<const std::string_view> integrator_names()
{
    return names;
}

std::unique_ptr<Integrator> make_integrator(std::string_view name,
                                            const IntegratorOptions& options)
{
    if (name == "ambient") {
        return std::make_unique<AmbientIntegrator>();
    }
    if (name == "normals") {
        return std::make_unique<NormalIntegrator>();
    }
    if (name == "phong") {
        return std::make_unique<PhongIntegrator>();
    }
    if (name == "whitted") {
        return std::make_unique<WhittedIntegrator>(options.max_depth);
    }
    throw std::invalid_argument("Unknown integrator '" + std::string{name} + "'");
}

}  // namespace lt
