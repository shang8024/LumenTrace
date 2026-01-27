#include "render/integrator.h"

#include "core/optics.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string>

namespace lt {
namespace {

// In the order of PathStrategy.
constexpr std::array<std::string_view, 3> strategy_names{"uniform", "cosine", "lights"};

// How many bounces a path makes before chance may end it.
constexpr int sure_bounces = 3;

constexpr double pi = std::numbers::pi;

// The share of a surface that is neither mirror nor glass, at one place and for one
// viewer. Of the light that arrives from a direction it sends to the viewer
//   albedo / pi                              evenly, whatever the direction, and
//   specular / pi * cos^shininess(angle)     as a highlight,
// where the angle is the one between the direction and the mirror image of the viewer's
// line of sight. The highlight has the shape of the one in direct_lighting. Seen from
// straight above, it sends on 2 * specular / (shininess + 2) of all the light that
// arrives.
class Scattering {
public:
    // The hit has its material, and to_viewer has unit length.
    Scattering(const Hit& hit, Vec3 to_viewer)
        : geometric_normal_(hit.facing_geometric_normal()),
          shading_normal_(hit.facing_shading_normal()),
          mirrored_(reflect(-to_viewer, shading_normal_)),
          albedo_(hit.material->color_at(hit.uv) * hit.material->diffuse),
          specular_(hit.material->specular),
          shininess_(hit.material->shininess)
    {
        // sample() serves the two parts as often as each is bright.
        const double diffuse = std::max({albedo_.r, albedo_.g, albedo_.b});
        const double highlight = 2.0 * specular_ / (shininess_ + 2.0);
        highlight_chance_ = highlight > 0.0 ? highlight / (diffuse + highlight) : 0.0;
    }

    Vec3 normal() const { return shading_normal_; }

    // What the viewer gets of the light from a direction of unit length: the two parts
    // above, times the cosine of the angle to the normal, because light from the side is
    // spread over more of the surface. Nothing from a direction behind the surface, where
    // a normal map can put some of them.
    Color response(Vec3 direction) const
    {
        const double cosine = dot(shading_normal_, direction);
        if (!(cosine > 0.0 && dot(geometric_normal_, direction) > 0.0)) {
            return {};
        }
        const double highlight = specular_ * lobe(direction);
        return (albedo_ + Color{highlight, highlight, highlight}) * (cosine / pi);
    }

    // A direction from which much light comes back: near the normal for the diffuse
    // part, and near the mirror direction for the highlight.
    Vec3 sample(Sampler& sampler) const
    {
        const bool highlight = highlight_chance_ > 0.0 && sampler.uniform() < highlight_chance_;
        const double x = sampler.uniform();
        const double y = sampler.uniform();
        return highlight ? rotate_z_to(mirrored_, unit_square_to_lobe(x, y, shininess_))
                         : rotate_z_to(shading_normal_, unit_square_to_cosine_hemisphere(x, y));
    }

    // How likely sample() is to give a direction, for each unit of solid angle.
    double density(Vec3 direction) const
    {
        const double cosine = std::max(0.0, dot(shading_normal_, direction));
        return ((1.0 - highlight_chance_) * cosine +
                highlight_chance_ * 0.5 * (shininess_ + 1.0) * lobe(direction)) /
               pi;
    }

private:
    // cos^shininess of the angle to the mirror direction. A right angle or more is
    // outside the highlight.
    double lobe(Vec3 direction) const
    {
        const double cosine = dot(mirrored_, direction);
        return specular_ > 0.0 && cosine > 0.0 ? std::pow(cosine, shininess_) : 0.0;
    }

    Vec3 geometric_normal_;  // Both normals are on the viewer's side.
    Vec3 shading_normal_;
    Vec3 mirrored_;  // The viewer's line of sight, as a mirror would send it on.
    Color albedo_;
    double specular_;
    double shininess_;
    double highlight_chance_;  // That sample() chooses a direction for the highlight.
};

bool is_black(Color color)
{
    return color.r == 0.0 && color.g == 0.0 && color.b == 0.0;
}

// Whether a path can aim at an object: it gives off light, and its shape can say where
// its surface is.
bool is_lamp(const SceneObject& object)
{
    return object.material.is_emissive() && object.shape->can_be_sampled();
}

// One point of a lamp's surface, which chance picks, as a point light for a place in the
// scene. The patch of surface that the point stands for has an area of 1 / density. It
// shines less to the side than straight out, by the cosine of the angle to its normal,
// and where the lamp has holes only its share of the surface is there. Empty if the point
// shows the place its back.
std::optional<PointLight> point_of_lamp(const SceneObject& lamp, Vec3 seen_from, Sampler& sampler)
{
    const double u = sampler.uniform();
    const double v = sampler.uniform();
    const SurfacePoint sample = *lamp.shape->sample_surface(u, v);
    const Vec3 outward = seen_from - sample.point;
    const double cosine = dot(sample.normal, outward) / length(outward);
    if (!(cosine > 0.0)) {
        return std::nullopt;
    }

    // The light is in front of the lamp's own surface, which would be in its way.
    const Material& material = lamp.material;
    return PointLight{spawn_ray(sample.point, sample.normal, outward).origin,
                      material.emission_at(sample.uv) *
                          (material.alpha_at(sample.uv) * cosine / sample.density)};
}

// What a point light sends to the viewer by way of a surface: its intensity over the
// square of its distance, times what the surface returns of it, if nothing is in the way.
Color lit_by(const PointLight& light, const Scene& scene, const Hit& hit,
             const Scattering& surface)
{
    const Vec3 offset = light.position - hit.point;
    const double distance_squared = dot(offset, offset);
    if (!(distance_squared > 0.0)) {
        return {};
    }
    const Vec3 to_light = offset * (1.0 / std::sqrt(distance_squared));
    const Color response = surface.response(to_light);
    if (is_black(response) || is_black(light.intensity)) {
        return {};
    }

    // The shadow ray ends at the light, and does not go on to an object behind it.
    const Vec3 start = spawn_ray(hit.point, hit.geometric_normal, to_light).origin;
    const Vec3 path = light.position - start;
    const double visibility = scene.visibility({start, normalized(path)}, 0.0, length(path));
    return light.intensity * response * (visibility / distance_squared);
}

// The light of one lamp, by way of a surface. Chance picks the lamp among the point
// lights and, with objects_too, the objects that are lamps. It stands for all of them, so
// its light counts as many times as there are lamps to pick from.
Color lit_by_one_lamp(const Scene& scene, const Hit& hit, const Scattering& surface,
                      bool objects_too, Sampler& sampler)
{
    const std::size_t points = scene.point_lights.size();
    std::size_t lamps = points;
    if (objects_too) {
        lamps += static_cast<std::size_t>(
            std::count_if(scene.objects.begin(), scene.objects.end(), is_lamp));
    }
    if (lamps == 0) {
        return {};
    }

    const double count = static_cast<double>(lamps);
    std::size_t chosen =
        std::min(lamps - 1, static_cast<std::size_t>(sampler.uniform() * count));
    if (chosen < points) {
        return lit_by(scene.point_lights[chosen], scene, hit, surface) * count;
    }
    chosen -= points;
    for (const SceneObject& object : scene.objects) {
        if (is_lamp(object) && chosen-- == 0) {
            const std::optional<PointLight> light = point_of_lamp(object, hit.point, sampler);
            return light ? lit_by(*light, scene, hit, surface) * count : Color{};
        }
    }
    return {};
}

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

    // Whether the surface that the path comes from has aimed at the objects that are
    // lamps. Their light is counted there, and not again when the path runs into one.
    bool lamps_counted = false;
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
        if (hit->front_face && !(lamps_counted && hit->shape->can_be_sampled())) {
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

            // A mirror or glass sends light on in one direction only, so it cannot aim.
            lamps_counted = false;
        } else {
            const Scattering surface(*hit, -ray.direction);

            // No path runs into a point light, so the surface looks for those whatever
            // the strategy. With PathStrategy::lights it looks for the objects that are
            // lamps too.
            const bool aim_at_objects = strategy_ == PathStrategy::lights;
            total += share * lit_by_one_lamp(scene, *hit, surface, aim_at_objects, sampler);
            lamps_counted = aim_at_objects;

            // The path goes on in a single direction to stand for all of them. What it
            // finds there counts the more the less likely that direction was: it is
            // divided by the density of the directions around it.
            double density = 0.5 / pi;  // All over the hemisphere.
            if (strategy_ == PathStrategy::uniform) {
                const double x = sampler.uniform();
                const double y = sampler.uniform();
                direction = rotate_z_to(surface.normal(), unit_square_to_hemisphere(x, y));
            } else {
                // For a surface without a highlight the density is cos / pi, and only the
                // albedo is left.
                direction = surface.sample(sampler);
                density = surface.density(direction);
            }

            // Nothing comes back from a black surface. Nor from a direction that a normal
            // map has put behind the surface: that light is lost.
            const Color response = surface.response(direction);
            if (is_black(response) || !(density > 0.0)) {
                return total;
            }
            share = share * response * (1.0 / density);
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
