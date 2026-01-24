#include "render/shading.h"

#include "math/ray.h"

#include <algorithm>
#include <cmath>

namespace lt {
namespace {

// A point to shade, on the side of its surface that the viewer sees.
struct LitPoint {
    const Scene& scene;
    const Material& material;
    Color color;
    Vec3 point;
    Vec3 surface_normal;
    Vec3 normal;  // For shading.
    Vec3 to_viewer;
};

// The light that a lamp sends to the point and on to the viewer.
Color light_from(const PointLight& light, const LitPoint& lit)
{
    // A lamp behind the surface cannot reach the side the viewer sees.
    const Vec3 offset = light.position - lit.point;
    if (!(dot(lit.surface_normal, offset) > 0.0 && dot(lit.normal, offset) > 0.0)) {
        return {};
    }

    const Vec3 to_light = normalized(offset);

    // The shadow ray ends at the lamp, and does not go on to an object behind it.
    const Vec3 start = spawn_ray(lit.point, lit.surface_normal, to_light).origin;
    const Vec3 path = light.position - start;
    const double visibility =
        lit.scene.visibility({start, normalized(path)}, 0.0, length(path));
    if (visibility == 0.0) {
        return {};
    }

    const Color diffuse = lit.color * (lit.material.diffuse * dot(lit.normal, to_light));

    // The highlight is brightest where the viewer looks along the mirror image
    // of the light's path.
    const Vec3 mirrored = reflect(-to_light, lit.normal);
    const double alignment = std::max(0.0, dot(mirrored, lit.to_viewer));
    const double specular = lit.material.specular * std::pow(alignment, lit.material.shininess);

    return light.intensity * (diffuse + Color{specular, specular, specular}) * visibility;
}

// The same for an area light. Each of its samples is a small lamp.
Color light_from(const AreaLight& light, const LitPoint& lit, int samples, Sampler& sampler)
{
    const Vec3 front = normalized(light.placement.normal_to_world({0.0, 0.0, 1.0}));
    const Color intensity = light.intensity * (1.0 / samples);

    Color total;
    sampler.sample_square(samples_per_side(samples), [&](double u, double v) {
        const Vec3 place = light.placement.point_to_world({2.0 * u - 1.0, 2.0 * v - 1.0, 0.0});
        const Vec3 outward = lit.point - place;
        if (!(dot(front, outward) > 0.0)) {
            return;
        }

        // If there is an object where the light is, the lamp is in front of it.
        const Vec3 position = spawn_ray(place, front, outward).origin;
        const Color filter = light.texture ? light.texture->at({u, v}) : Color{1.0, 1.0, 1.0};
        total += light_from(PointLight{position, intensity * filter}, lit);
    });
    return total;
}

}  // namespace

Color ambient_lighting(const Scene& scene, const SceneHit& hit)
{
    const Material& material = hit.object->material;
    return material.color_at(hit.hit.uv) * material.ambient * scene.ambient_light;
}

Color direct_lighting(const Scene& scene, const SceneHit& hit, Vec3 to_viewer, int light_samples,
                      Sampler& sampler)
{
    const Material& material = hit.object->material;
    const double side = hit.hit.front_face ? 1.0 : -1.0;
    const LitPoint lit{
        .scene = scene,
        .material = material,
        .color = material.color_at(hit.hit.uv),
        .point = hit.hit.point,
        .surface_normal = hit.hit.normal * side,
        .normal = hit.hit.shading_normal * side,
        .to_viewer = to_viewer,
    };

    Color total = ambient_lighting(scene, hit);
    if (hit.hit.front_face) {
        total += material.emission_at(hit.hit.uv);
    }
    for (const PointLight& light : scene.lights) {
        total += light_from(light, lit);
    }
    for (const AreaLight& light : scene.area_lights) {
        total += light_from(light, lit, light_samples, sampler);
    }
    return total;
}

}  // namespace lt
