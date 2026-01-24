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

int checked_light_samples(int samples)
{
    if (samples_per_side(samples) == 0) {
        throw std::invalid_argument("The number of samples of a light must be a square");
    }
    return samples;
}

// What a ray sees, if color_at(hit) is the colour of a surface. Where the surface has
// a hole, the ray goes on to what is behind it.
template <typename ColorAt>
Color seen_along(const Scene& scene, const Ray& ray, ColorAt color_at)
{
    Color total;
    double share = 1.0;  // Of what is still to come.
    double t_min = 0.0;
    while (const std::optional<SceneHit> hit = scene.closest_hit(ray, t_min, infinity)) {
        const double alpha = hit->object->material.alpha_at(hit->hit.uv);
        if (alpha > 0.0) {
            total += color_at(*hit) * (share * alpha);
        }
        share *= 1.0 - alpha;
        if (share == 0.0) {
            return total;
        }
        t_min = hit->hit.t;
    }
    return total + scene.background * share;
}

// The share of light that gets through some thickness of glass, by Beer's law.
Color share_through(Color glass, double thickness)
{
    return {std::pow(glass.r, thickness), std::pow(glass.g, thickness),
            std::pow(glass.b, thickness)};
}

}  // namespace

Color AmbientIntegrator::radiance(const Scene& scene, const Ray& ray, Sampler&) const
{
    return seen_along(scene, ray,
                      [&](const SceneHit& hit) { return ambient_lighting(scene, hit); });
}

Color NormalIntegrator::radiance(const Scene& scene, const Ray& ray, Sampler&) const
{
    return seen_along(scene, ray, [](const SceneHit& hit) {
        const Vec3 normal = hit.hit.shading_normal;
        return Color{0.5 * (normal.x + 1.0), 0.5 * (normal.y + 1.0), 0.5 * (normal.z + 1.0)};
    });
}

PhongIntegrator::PhongIntegrator(int light_samples)
    : light_samples_(checked_light_samples(light_samples))
{
}

Color PhongIntegrator::radiance(const Scene& scene, const Ray& ray, Sampler& sampler) const
{
    return seen_along(scene, ray, [&](const SceneHit& hit) {
        return direct_lighting(scene, hit, -ray.direction, light_samples_, sampler);
    });
}

WhittedIntegrator::WhittedIntegrator(int max_depth, int light_samples)
    : max_depth_(max_depth), light_samples_(checked_light_samples(light_samples))
{
    if (max_depth < 0) {
        throw std::invalid_argument("The mirror depth must not be negative");
    }
}

Color WhittedIntegrator::radiance(const Scene& scene, const Ray& ray, Sampler& sampler) const
{
    return trace(scene, ray, max_depth_, sampler);
}

Color WhittedIntegrator::trace(const Scene& scene, const Ray& ray, int bounces_left,
                               Sampler& sampler) const
{
    return seen_along(scene, ray, [&](const SceneHit& hit) {
        // A ray that hits glass from the inside has come through the glass.
        const Color seen = trace_from(hit, scene, ray, bounces_left, sampler);
        const Material& material = hit.object->material;
        const bool through_glass = material.transparency > 0.0 && !hit.hit.front_face;
        return through_glass ? seen * share_through(material.color, hit.hit.t) : seen;
    });
}

Color WhittedIntegrator::trace_from(const SceneHit& scene_hit, const Scene& scene, const Ray& ray,
                                    int bounces_left, Sampler& sampler) const
{
    const Color shaded =
        direct_lighting(scene, scene_hit, -ray.direction, light_samples_, sampler);
    const Material& material = scene_hit.object->material;
    const double glass = material.transparency;
    double mirror = material.reflectivity;
    if ((mirror == 0.0 && glass == 0.0) || bounces_left == 0) {
        return shaded;
    }

    // The normals on the side that the ray comes from.
    const Hit& hit = scene_hit.hit;
    const double side = hit.front_face ? 1.0 : -1.0;
    const Vec3 surface_normal = hit.normal * side;
    const Vec3 normal = hit.shading_normal * side;

    const auto seen_in = [&](Vec3 direction) {
        const Ray onward = spawn_ray(hit.point, hit.normal, direction);
        return trace(scene, onward, bounces_left - 1, sampler);
    };

    // The shading normal can send light to the wrong side of the surface. It then goes
    // along the surface.
    Color total = shaded * (1.0 - mirror - glass);
    if (glass > 0.0) {
        const double ratio = hit.front_face ? 1.0 / material.ior : material.ior;
        const double reflected = fresnel_reflectance(-dot(ray.direction, normal), ratio);
        if (const std::optional<Vec3> refracted = refract(ray.direction, normal, ratio)) {
            total += seen_in(turned_to_side(*refracted, -surface_normal)) *
                     (glass * (1.0 - reflected));
        }
        mirror += glass * reflected;
    }
    if (mirror > 0.0) {
        total += seen_in(turned_to_side(reflect(ray.direction, normal), surface_normal)) * mirror;
    }
    return total;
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
        return std::make_unique<PhongIntegrator>(options.light_samples);
    }
    if (name == "whitted") {
        return std::make_unique<WhittedIntegrator>(options.max_depth, options.light_samples);
    }
    throw std::invalid_argument("Unknown integrator '" + std::string{name} + "'");
}

}  // namespace lt
