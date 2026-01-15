#include "render/integrator.h"

#include "render/shading.h"

#include <array>
#include <limits>
#include <stdexcept>
#include <string>

namespace lt {
namespace {

constexpr std::array<std::string_view, 3> names{"ambient", "normals", "phong"};
constexpr double infinity = std::numeric_limits<double>::infinity();

}  // namespace

Color AmbientIntegrator::radiance(const Scene& scene, const Ray& ray) const
{
    const std::optional<SceneHit> hit = scene.closest_hit(ray, 0.0, infinity);
    if (!hit) {
        return scene.background;
    }

    return ambient_lighting(scene, hit->object->material);
}

Color NormalIntegrator::radiance(const Scene& scene, const Ray& ray) const
{
    const std::optional<SceneHit> hit = scene.closest_hit(ray, 0.0, infinity);
    if (!hit) {
        return scene.background;
    }

    const Vec3 normal = hit->hit.normal;
    return {0.5 * (normal.x + 1.0), 0.5 * (normal.y + 1.0), 0.5 * (normal.z + 1.0)};
}

Color PhongIntegrator::radiance(const Scene& scene, const Ray& ray) const
{
    const std::optional<SceneHit> hit = scene.closest_hit(ray, 0.0, infinity);
    if (!hit) {
        return scene.background;
    }

    return direct_lighting(scene, *hit, -ray.direction);
}

std::span<const std::string_view> integrator_names()
{
    return names;
}

std::unique_ptr<Integrator> make_integrator(std::string_view name)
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
    throw std::invalid_argument("Unknown integrator '" + std::string{name} + "'");
}

}  // namespace lt
