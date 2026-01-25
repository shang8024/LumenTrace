#include "render/integrator.h"

#include "core/optics.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string>

namespace lt {
namespace {

constexpr std::array<std::string_view, 4> names{"ambient", "normals", "whitted", "path"};

int checked_light_samples(int samples)
{
    if (grid_side(samples) == 0) {
        throw std::invalid_argument("The number of samples of a light must be a square");
    }
    return samples;
}

// What a ray sees, if color_at(hit) is the colour of a surface. Where the surface has
// a hole, the ray goes on to what is behind it.
template <typename ColorAt>
Color composite_along_ray(const Scene& scene, const Ray& ray, ColorAt color_at)
{
    Color total;
    double share = 1.0;  // Of what is still to come.
    double t_min = 0.0;
    while (const std::optional<Hit> hit = scene.closest_hit(ray, t_min, infinity)) {
        const double alpha = hit->material->alpha_at(hit->uv);
        if (alpha > 0.0) {
            total += color_at(*hit) * (share * alpha);
        }
        share *= 1.0 - alpha;
        if (share == 0.0) {
            return total;
        }
        t_min = hit->t;
    }
    return total + scene.background * share;
}

// The share of light that gets through some thickness of glass, by Beer's law.
Color beer_transmittance(Color glass, double thickness)
{
    return {std::pow(glass.r, thickness), std::pow(glass.g, thickness),
            std::pow(glass.b, thickness)};
}

// Light that reaches every surface equally, off a surface of some colour.
Color ambient_lighting(const Scene& scene, const Material& material, Color surface_color)
{
    return surface_color * material.ambient * scene.ambient_light;
}

// A point to shade, on the side of its surface that the viewer sees.
struct ShadingPoint {
    const Scene& scene;
    const Material& material;
    Color color;
    Vec3 point;
    Vec3 geometric_normal;
    Vec3 shading_normal;
    Vec3 to_viewer;
};

// The light that a lamp sends to the point and on to the viewer.
Color shade_point_light(const PointLight& light, const ShadingPoint& surface)
{
    // A lamp behind the surface cannot reach the side the viewer sees.
    const Vec3 offset = light.position - surface.point;
    if (!(dot(surface.geometric_normal, offset) > 0.0 &&
          dot(surface.shading_normal, offset) > 0.0)) {
        return {};
    }

    const Vec3 to_light = normalized(offset);

    // The shadow ray ends at the lamp, and does not go on to an object behind it.
    const Vec3 start = spawn_ray(surface.point, surface.geometric_normal, to_light).origin;
    const Vec3 path = light.position - start;
    const double visibility =
        surface.scene.visibility({start, normalized(path)}, 0.0, length(path));
    if (visibility == 0.0) {
        return {};
    }

    const Color diffuse =
        surface.color * (surface.material.diffuse * dot(surface.shading_normal, to_light));

    // The highlight is brightest where the viewer looks along the mirror image
    // of the light's path.
    const Vec3 mirrored = reflect(-to_light, surface.shading_normal);
    const double alignment = std::max(0.0, dot(mirrored, surface.to_viewer));
    const double specular =
        surface.material.specular * std::pow(alignment, surface.material.shininess);

    return light.intensity * (diffuse + Color{specular, specular, specular}) * visibility;
}

// The same for an object that gives off light. Each sample of its surface is a small
// lamp.
Color shade_area_light(const SceneObject& light, const ShadingPoint& surface, int samples,
                       Sampler& sampler)
{
    const Material& material = light.material;
    const Color intensity = material.emission * (1.0 / samples);

    Color total;
    sampler.sample_unit_square(grid_side(samples), [&](double u, double v) {
        const std::optional<SurfacePoint> sample = light.shape->sample_surface(u, v);
        if (!sample) {
            return;
        }

        // Only the front shines.
        const Vec3 outward = surface.point - sample->point;
        if (!(dot(sample->normal, outward) > 0.0)) {
            return;
        }

        // The lamp is in front of the light's own surface, which would block it.
        const Vec3 position = spawn_ray(sample->point, sample->normal, outward).origin;
        const Color filter =
            material.texture ? material.texture->sample(sample->uv) : Color{1.0, 1.0, 1.0};
        total += shade_point_light(PointLight{position, intensity * filter}, surface);
    });
    return total;
}

}  // namespace

Color direct_lighting(const Scene& scene, const Hit& hit, Vec3 to_viewer, int light_samples,
                      Sampler& sampler)
{
    const Material& material = *hit.material;
    const ShadingPoint surface{
        .scene = scene,
        .material = material,
        .color = material.color_at(hit.uv),
        .point = hit.point,
        .geometric_normal = hit.facing_geometric_normal(),
        .shading_normal = hit.facing_shading_normal(),
        .to_viewer = to_viewer,
    };

    Color total = ambient_lighting(scene, material, surface.color);
    if (hit.front_face) {
        total += material.emission_at(hit.uv);
    }
    for (const PointLight& light : scene.point_lights) {
        total += shade_point_light(light, surface);
    }
    for (const SceneObject& object : scene.objects) {
        if (object.material.is_emissive()) {
            total += shade_area_light(object, surface, light_samples, sampler);
        }
    }
    return total;
}

Color AmbientIntegrator::radiance(const Scene& scene, const Ray& ray, Sampler&) const
{
    return composite_along_ray(scene, ray, [&](const Hit& hit) {
        return ambient_lighting(scene, *hit.material, hit.material->color_at(hit.uv));
    });
}

Color NormalIntegrator::radiance(const Scene& scene, const Ray& ray, Sampler&) const
{
    return composite_along_ray(scene, ray, [](const Hit& hit) {
        return (hit.shading_normal + Vec3{1.0, 1.0, 1.0}) * 0.5;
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
    return composite_along_ray(scene, ray, [&](const Hit& hit) {
        // A ray that hits glass from the inside has come through the glass.
        const Color seen = shade_hit(hit, scene, ray, bounces_left, sampler);
        const Material& material = *hit.material;
        const bool through_glass = material.transparency > 0.0 && !hit.front_face;
        return through_glass ? seen * beer_transmittance(material.color, hit.t) : seen;
    });
}

Color WhittedIntegrator::shade_hit(const Hit& hit, const Scene& scene, const Ray& ray,
                                   int bounces_left, Sampler& sampler) const
{
    const Color shaded = direct_lighting(scene, hit, -ray.direction, light_samples_, sampler);
    const Material& material = *hit.material;
    const double glass = material.transparency;
    double mirror = material.reflectivity;
    if ((mirror == 0.0 && glass == 0.0) || bounces_left == 0) {
        return shaded;
    }

    // The normals on the side that the ray comes from. The laws of reflection and
    // refraction need a normal that faces the ray, so one that faces away is turned back
    // just far enough.
    const Vec3 geometric_normal = hit.facing_geometric_normal();
    const Vec3 shading_normal = clamp_to_hemisphere(hit.facing_shading_normal(), -ray.direction);

    const auto trace_secondary = [&](Vec3 direction) {
        const Ray onward = spawn_ray(hit.point, hit.geometric_normal, direction);
        return trace(scene, onward, bounces_left - 1, sampler);
    };

    // The shading normal can send light to the wrong side of the surface. It then goes
    // along the surface.
    Color total = shaded * (1.0 - mirror - glass);
    if (glass > 0.0) {
        const double ratio = hit.front_face ? 1.0 / material.ior : material.ior;
        const double reflected = fresnel_reflectance(-dot(ray.direction, shading_normal), ratio);
        if (const std::optional<Vec3> refracted = refract(ray.direction, shading_normal, ratio)) {
            total += trace_secondary(clamp_to_hemisphere(*refracted, -geometric_normal)) *
                     (glass * (1.0 - reflected));
        }
        mirror += glass * reflected;
    }
    if (mirror > 0.0) {
        const Vec3 reflected = reflect(ray.direction, shading_normal);
        total += trace_secondary(clamp_to_hemisphere(reflected, geometric_normal)) * mirror;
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
    if (name == "whitted") {
        return std::make_unique<WhittedIntegrator>(options.max_depth, options.light_samples);
    }
    if (name == "path") {
        return std::make_unique<PathIntegrator>(options.max_depth, options.path_strategy);
    }
    throw std::invalid_argument("Unknown integrator '" + std::string{name} + "'");
}

}  // namespace lt
