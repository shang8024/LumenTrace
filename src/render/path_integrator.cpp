#include "render/integrator.h"

#include <algorithm>
#include <optional>
#include <stdexcept>

namespace lt {
namespace {

// How many bounces a path makes before chance may end it.
constexpr int sure_bounces = 3;

}  // namespace

PathIntegrator::PathIntegrator(int max_depth)
    : max_depth_(max_depth)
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

        if (hit->front_face) {
            total += share * material.emission_at(hit->uv);
        }
        if (bounces == max_depth_) {
            return total;
        }
        ++bounces;

        // A surface that scatters light evenly sends on, of the light that arrives from
        // one direction, albedo / pi * cos(angle to the normal). The path follows a
        // single direction out of the hemisphere's 2 pi, each as likely, to stand for
        // all of them. So what it finds counts 2 pi times.
        const double scattering = 1.0 - material.reflectivity - material.transparency;
        const Color albedo = material.color_at(hit->uv) * (material.diffuse * scattering);
        const double height = sampler.uniform();
        const double around = sampler.uniform();
        const Vec3 direction = rotate_z_to(hit->facing_shading_normal(),
                                           unit_square_to_hemisphere(height, around));
        const double cosine = height;
        share = share * albedo * (2.0 * cosine);

        // Nothing comes back from a black surface. Nor from a direction that a normal map
        // has put behind the surface: that light is lost.
        const bool black = share.r == 0.0 && share.g == 0.0 && share.b == 0.0;
        if (black || !(dot(direction, hit->facing_geometric_normal()) > 0.0)) {
            return total;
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
