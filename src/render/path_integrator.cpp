#include "render/integrator.h"

#include "core/optics.h"

#include <algorithm>
#include <array>
#include <optional>
#include <stdexcept>
#include <string>

namespace lt {
namespace {

// In the order of PathStrategy.
constexpr std::array<std::string_view, 2> strategy_names{"uniform", "cosine"};

// How many bounces a path makes before chance may end it.
constexpr int sure_bounces = 3;

}  // namespace

std::span<const std::string_view> path_strategy_names()
{
    return strategy_names;
}

PathStrategy parse_path_strategy(std::string_view name)
{
    const auto found = std::find(strategy_names.begin(), strategy_names.end(), name);
    if (found == strategy_names.end()) {
        throw std::invalid_argument("Unknown path strategy '" + std::string{name} + "'");
    }
    return static_cast<PathStrategy>(found - strategy_names.begin());
}

PathIntegrator::PathIntegrator(int max_depth, PathStrategy strategy)
    : max_depth_(max_depth), strategy_(strategy)
{
    if (max_depth < 0) {
        throw std::invalid_argument("The path depth must not be negative");
    }
}

Color PathIntegrator::radiance(const Scene& scene, const Ray& camera_ray, Sampler& sampler) const
{
    Color total;
    Color share{1.0, 1.0, 1.0};  // Of the light that the path finds from here on.
    Ray ray = camera_ray;
    double t_min = 0.0;
    int bounces = 0;
    for (;;) {
        const std::optional<Hit> hit = scene.closest_hit(ray, t_min, infinity);
        if (!hit) {
            return total + share * scene.background;
        }
        const Material& material = *hit->material;

        // Where the surface is there only in part, chance decides whether the path meets
        // it. If not, it goes on along the same ray, which is not a bounce.
        const double alpha = material.alpha_at(hit->uv);
        if (alpha < 1.0 && !(sampler.uniform() < alpha)) {
            t_min = hit->t;
            continue;
        }

        // A path that meets glass from the inside has come through the glass.
        if (material.transparency > 0.0 && !hit->front_face) {
            share = share * beer_transmittance(material.color, hit->t);
        }
        if (hit->front_face) {
            total += share * material.emission_at(hit->uv);
        }
        if (bounces == max_depth_) {
            return total;
        }
        ++bounces;

        // Chance decides which share of the surface the path meets: mirror, glass, or the
        // rest, which scatters light.
        const Vec3 geometric_normal = hit->facing_geometric_normal();
        const double mirror = material.reflectivity;
        const double glass = material.transparency;
        const double pick = mirror + glass > 0.0 ? sampler.uniform() : 1.0;
        Vec3 direction;
        if (pick < mirror + glass) {
            // The laws of reflection and refraction need a normal that faces the ray, so
            // one that faces away is turned back just far enough. A direction that the
            // shading normal sends to the wrong side of the surface goes along the
            // surface.
            const Vec3 normal = clamp_to_hemisphere(hit->facing_shading_normal(), -ray.direction);
            std::optional<Vec3> refracted;
            if (pick >= mirror) {
                // Glass reflects a share of the light and lets the rest through. The path
                // goes one of the two ways, each as often as its share is large.
                const double ratio = hit->front_face ? 1.0 / material.ior : material.ior;
                const double reflected = fresnel_reflectance(-dot(ray.direction, normal), ratio);
                if (!(sampler.uniform() < reflected)) {
                    refracted = refract(ray.direction, normal, ratio);
                }
            }
            direction =
                refracted
                    ? clamp_to_hemisphere(*refracted, -geometric_normal)
                    : clamp_to_hemisphere(reflect(ray.direction, normal), geometric_normal);
        } else {
            // A surface that scatters light evenly sends on, of the light that arrives
            // from one direction, albedo / pi * cos(angle to the normal). The path
            // follows a single direction to stand for all of them. What it finds there
            // counts the more the less likely that direction was: it is divided by the
            // density of the directions around it.
            const Color albedo = material.color_at(hit->uv) * material.diffuse;
            const double x = sampler.uniform();
            const double y = sampler.uniform();
            Vec3 around_normal;
            double weight = 1.0;  // cos / pi / density.
            if (strategy_ == PathStrategy::uniform) {
                // The density is 1 / (2 pi) all over the hemisphere.
                around_normal = unit_square_to_hemisphere(x, y);
                weight = 2.0 * around_normal.z;
            } else {
                // The density is cos / pi, and only the albedo is left.
                around_normal = unit_square_to_cosine_hemisphere(x, y);
            }
            direction = rotate_z_to(hit->facing_shading_normal(), around_normal);
            share = share * albedo * weight;

            // Nothing comes back from a black surface. Nor from a direction that a normal
            // map has put behind the surface: that light is lost.
            const bool black = share.r == 0.0 && share.g == 0.0 && share.b == 0.0;
            if (black || !(dot(direction, geometric_normal) > 0.0)) {
                return total;
            }
        }

        // Russian roulette. A path that has little light left to bring is not worth its
        // cost, so chance ends it: it goes on as often as its largest share says. One
        // that goes on counts for those that ended too. So the mean of many paths is
        // what it would be if none had ended.
        const double survival = std::max({share.r, share.g, share.b});
        if (bounces > sure_bounces && survival < 1.0) {
            if (!(sampler.uniform() < survival)) {
                return total;
            }
            share = share * (1.0 / survival);
        }
        ray = spawn_ray(hit->point, hit->geometric_normal, direction);
        t_min = 0.0;
    }
}

}  // namespace lt
