#include "render/shading.h"

#include "math/ray.h"

#include <algorithm>
#include <cmath>

namespace lt {

Color ambient_lighting(const Scene& scene, const SceneHit& hit)
{
    const Material& material = hit.object->material;
    return material.color_at(hit.hit.uv) * material.ambient * scene.ambient_light;
}

Color direct_lighting(const Scene& scene, const SceneHit& hit, Vec3 to_viewer)
{
    const Material& material = hit.object->material;
    const Color color = material.color_at(hit.hit.uv);
    const Vec3 normal = hit.hit.front_face ? hit.hit.normal : -hit.hit.normal;

    Color total = ambient_lighting(scene, hit);
    for (const PointLight& light : scene.lights) {
        // A lamp behind the surface cannot reach the side the viewer sees.
        const Vec3 offset = light.position - hit.hit.point;
        if (!(dot(normal, offset) > 0.0)) {
            continue;
        }

        const Vec3 to_light = normalized(offset);
        const Ray shadow_ray = spawn_ray(hit.hit.point, normal, to_light);
        if (scene.occluded(shadow_ray, 0.0, length(offset))) {
            continue;
        }

        const Color diffuse = color * (material.diffuse * dot(normal, to_light));

        // The highlight is brightest where the viewer looks along the mirror
        // image of the light's path.
        const Vec3 mirrored = reflect(-to_light, normal);
        const double alignment = std::max(0.0, dot(mirrored, to_viewer));
        const double specular = material.specular * std::pow(alignment, material.shininess);

        total += light.intensity * (diffuse + Color{specular, specular, specular});
    }
    return total;
}

}  // namespace lt
