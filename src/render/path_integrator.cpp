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
constexpr std::array<std::string_view, 4> strategy_names{"uniform", "cosine", "lights", "mis"};

constexpr int sure_bounces = 3;

// Of the times that a surface picks a lamp, the share that gives every lamp the same chance.
constexpr double even_picks = 0.1;

constexpr double pi = std::numbers::pi;

// Diffuse plus Phong-lobe BRDF: (albedo + specular * cos(theta)^shininess) / pi.
// theta is measured from the perfect reflection direction.
class Scattering {
public:
    Scattering(const Hit& hit, Vec3 to_viewer)
        : geometric_normal_(hit.facing_geometric_normal()),
          shading_normal_(hit.facing_shading_normal()),
          mirrored_(reflect(-to_viewer, shading_normal_)),
          albedo_(hit.material->color_at(hit.uv) * hit.material->diffuse),
          specular_(hit.material->specular),
          shininess_(hit.material->shininess)
    {
        const double diffuse = std::max({albedo_.r, albedo_.g, albedo_.b});
        const double highlight = 2.0 * specular_ / (shininess_ + 2.0);
        highlight_chance_ = highlight > 0.0 ? highlight / (diffuse + highlight) : 0.0;
    }

    Vec3 normal() const { return shading_normal_; }

    // Return BRDF times the shading cosine. Reject directions below the geometric surface.
    Color response(Vec3 direction) const
    {
        const double cosine = dot(shading_normal_, direction);
        if (!(cosine > 0.0 && dot(geometric_normal_, direction) > 0.0)) {
            return {};
        }
        const double highlight = specular_ * lobe(direction);
        return (albedo_ + Color{highlight, highlight, highlight}) * (cosine / pi);
    }

    Vec3 sample(Sampler& sampler) const
    {
        const bool highlight = highlight_chance_ > 0.0 && sampler.uniform() < highlight_chance_;
        const Vec2 point = sampler.unit_square_point();
        return highlight
                   ? rotate_z_to(mirrored_, unit_square_to_lobe(point.x, point.y, shininess_))
                   : rotate_z_to(shading_normal_,
                                 unit_square_to_cosine_hemisphere(point.x, point.y));
    }

    // Sampling PDF per unit solid angle.
    double density(Vec3 direction) const
    {
        const double cosine = std::max(0.0, dot(shading_normal_, direction));
        return ((1.0 - highlight_chance_) * cosine +
                highlight_chance_ * 0.5 * (shininess_ + 1.0) * lobe(direction)) /
               pi;
    }

private:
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

// Bias light selection toward estimated contribution, with a uniform fallback
// for lights the estimate misses.
class LampChoice {
public:
    LampChoice(const Scene& scene, bool objects_too, Vec3 place, Vec3 normal)
        : scene_(&scene),
          place_(place),
          normal_(normal),
          count_(scene.point_lights.size() + (objects_too ? scene.lamps().size() : 0))
    {
        double total = 0.0;
        for (std::size_t lamp = 0; lamp < count_; ++lamp) {
            total += brightness(lamp);
        }
        const double even = total > 0.0 ? even_picks : 1.0;
        even_chance_ = even / static_cast<double>(count_);
        scale_ = total > 0.0 ? (1.0 - even) / total : 0.0;
    }

    // The lamps have numbers: first come the point lights, then Scene::lamps().
    std::size_t count() const { return count_; }

    // The lamp for a number from 0 to 1. There must be a lamp.
    std::size_t pick(double number) const
    {
        for (std::size_t lamp = 0; lamp + 1 < count_; ++lamp) {
            number -= chance(lamp);
            if (number < 0.0) {
                return lamp;
            }
        }
        return count_ - 1;
    }

    double chance(std::size_t lamp) const { return even_chance_ + scale_ * brightness(lamp); }

    // The same for the lamp that is an object with this shape, and 0 if there is none.
    double chance_of_object(const Shape& shape) const
    {
        for (std::size_t lamp = scene_->point_lights.size(); lamp < count_; ++lamp) {
            const std::size_t object = scene_->lamps()[lamp - scene_->point_lights.size()].object;
            if (scene_->objects()[object].shape.get() == &shape) {
                return chance(lamp);
            }
        }
        return 0.0;
    }

private:
    double brightness(std::size_t lamp) const
    {
        const std::size_t points = scene_->point_lights.size();
        if (lamp < points) {
            const PointLight& light = scene_->point_lights[lamp];
            return brightness(light.position, 0.0, light.intensity);
        }
        const Lamp& object = scene_->lamps()[lamp - points];
        return brightness(object.center, object.radius, object.intensity);
    }

    // Estimate the cosine from the top of the light's bounding sphere so lights
    // that straddle the hemisphere still get weight.
    double brightness(Vec3 center, double radius, Color intensity) const
    {
        const Vec3 offset = center - place_;
        const double height = dot(normal_, offset) + radius;
        if (!(height > 0.0)) {
            return 0.0;
        }
        const double distance = std::max(length(offset), radius);
        return (intensity.r + intensity.g + intensity.b) * height /
               (distance * distance * distance);
    }

    const Scene* scene_;
    Vec3 place_;
    Vec3 normal_;  // On the side that is lit.
    std::size_t count_;
    double even_chance_;
    double scale_;
};

// An emitter sample and its projected world-space area, or a point light with area zero.
struct SeenLamp {
    PointLight light;
    double area = 0.0;  // 0 for a point light, which has no surface.
};

// Convert the surface PDF to projected area at the receiver; reject back-facing samples.
std::optional<SeenLamp> point_of_lamp(const SceneObject& lamp, Vec3 seen_from, Sampler& sampler)
{
    const Vec2 place = sampler.unit_square_point();
    const SurfacePoint sample = *lamp.shape->sample_surface(place.x, place.y);
    const Vec3 outward = seen_from - sample.point;
    const double cosine = dot(sample.normal, outward) / length(outward);
    if (!(cosine > 0.0)) {
        return std::nullopt;
    }

    // The light is in front of the lamp's own surface, which would be in its way.
    const Material& material = lamp.material;
    const double area = cosine / sample.density;
    return SeenLamp{{spawn_ray(sample.point, sample.normal, outward).origin,
                     material.emission_at(sample.uv) * (material.alpha_at(sample.uv) * area)},
                    area};
}

// MIS power heuristic for two solid-angle PDFs. The current technique's PDF is positive.
double power_heuristic(double ours, double theirs)
{
    const double ratio = theirs / ours;
    return 1.0 / (1.0 + ratio * ratio);
}

// Sample one light and weight by its selection probability and, for MIS, its technique weight.
Color lit_by_one_lamp(const Scene& scene, const Hit& hit, const Scattering& surface,
                      const LampChoice& choice, bool shared, Sampler& sampler)
{
    if (choice.count() == 0) {
        return {};
    }
    const std::size_t picked = choice.pick(sampler.uniform());
    const double chance = choice.chance(picked);

    SeenLamp lamp;
    if (const std::size_t points = scene.point_lights.size(); picked < points) {
        lamp.light = scene.point_lights[picked];
    } else {
        const SceneObject& object = scene.objects()[scene.lamps()[picked - points].object];
        const std::optional<SeenLamp> point = point_of_lamp(object, hit.point, sampler);
        if (!point) {
            return {};
        }
        lamp = *point;
    }

    const Vec3 offset = lamp.light.position - hit.point;
    const double distance_squared = dot(offset, offset);
    if (!(distance_squared > 0.0)) {
        return {};
    }
    const Vec3 to_light = offset * (1.0 / std::sqrt(distance_squared));
    const Color response = surface.response(to_light);
    if (is_black(response) || is_black(lamp.light.intensity)) {
        return {};
    }

    double weight = 1.0 / (chance * distance_squared);
    if (shared && lamp.area > 0.0) {
        // Convert sampled area to a solid-angle PDF at the shading point.
        const double aimed = chance * distance_squared / lamp.area;
        weight *= power_heuristic(aimed, surface.density(to_light));
    }

    // Limit the shadow ray to the segment ending at the light.
    const Vec3 start = spawn_ray(hit.point, hit.geometric_normal, to_light).origin;
    const Vec3 path = lamp.light.position - start;
    const double visibility = scene.visibility({start, normalized(path)}, 0.0, length(path));
    return lamp.light.intensity * response * (weight * visibility);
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

    const bool aims_at_objects =
        strategy_ == PathStrategy::lights || strategy_ == PathStrategy::mis;

    // Keep the previous bounce's light selector and direction PDF for emissive hits.
    std::optional<LampChoice> aimed;
    double direction_density = 0.0;
    for (;;) {
        const std::optional<Hit> hit = scene.closest_hit(ray, t_min, infinity);
        if (!hit) {
            return total + share * scene.background;
        }
        const Material& material = *hit->material;

        // Passing through an alpha cutout does not consume a bounce.
        const double alpha = material.alpha_at(hit->uv);
        if (alpha < 1.0 && !(sampler.uniform() < alpha)) {
            t_min = hit->t;
            continue;
        }

        // A path that meets glass from the inside has come through the glass.
        if (material.transparency > 0.0 && !hit->front_face) {
            share = share * beer_transmittance(material.color, hit->t);
        }
        if (hit->front_face && material.is_emissive()) {
            // Skip emission already counted by direct sampling, or apply the complementary MIS weight.
            double counts = 1.0;
            if (aimed && hit->shape->can_be_sampled()) {
                counts = 0.0;
                if (strategy_ == PathStrategy::mis) {
                    const double area = -dot(hit->geometric_normal, ray.direction) /
                                        hit->shape->sample_density(*hit);
                    const double aiming =
                        aimed->chance_of_object(*hit->shape) * hit->t * hit->t / area;
                    counts = power_heuristic(direction_density, aiming);
                }
            }
            total += share * material.emission_at(hit->uv) * counts;
        }
        if (bounces == max_depth_) {
            return total;
        }
        ++bounces;

        const Vec3 geometric_normal = hit->facing_geometric_normal();
        const double mirror = material.reflectivity;
        const double glass = material.transparency;
        const double pick = mirror + glass > 0.0 ? sampler.uniform() : 1.0;
        Vec3 direction;
        if (pick < mirror + glass) {
            // Keep the shading normal on the incident side and constrain the outgoing ray
            // to the appropriate geometric side.
            const Vec3 normal = clamp_to_hemisphere(hit->facing_shading_normal(), -ray.direction);
            std::optional<Vec3> refracted;
            if (pick >= mirror) {
                // Sample reflection or transmission in proportion to Fresnel reflectance.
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
            aimed.reset();
        } else {
            const Scattering surface(*hit, -ray.direction);

            // Point lights need direct sampling because a path cannot hit them.
            const LampChoice choice(scene, aims_at_objects, hit->point, geometric_normal);
            const bool shared = strategy_ == PathStrategy::mis;
            total += share * lit_by_one_lamp(scene, *hit, surface, choice, shared, sampler);
            if (aims_at_objects) {
                aimed = choice;
            }

            double density = 0.5 / pi;  // All over the hemisphere.
            if (strategy_ == PathStrategy::uniform) {
                const Vec2 point = sampler.unit_square_point();
                direction = rotate_z_to(surface.normal(),
                                        unit_square_to_hemisphere(point.x, point.y));
            } else {
                // For pure Lambertian scattering, the cosine-weighted PDF cancels the cosine term.
                direction = surface.sample(sampler);
                density = surface.density(direction);
            }

            const Color response = surface.response(direction);
            if (is_black(response) || !(density > 0.0)) {
                return total;
            }
            share = share * response * (1.0 / density);
            direction_density = density;
        }

        // Russian roulette: divide surviving throughput by its survival probability.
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
