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

// How many bounces a path makes before chance may end it.
constexpr int sure_bounces = 3;

// Of the times that a surface picks a lamp, the share that gives every lamp the same chance.
constexpr double even_picks = 0.1;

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
        const Vec2 point = sampler.unit_square_point();
        return highlight
                   ? rotate_z_to(mirrored_, unit_square_to_lobe(point.x, point.y, shininess_))
                   : rotate_z_to(shading_normal_,
                                 unit_square_to_cosine_hemisphere(point.x, point.y));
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

// How a place on a surface picks a lamp to aim at: one of the point lights or, with
// objects_too, of the objects that are lamps. The brighter a lamp makes the place, the more
// often it is picked. How bright is only a guess, which takes every lamp for a point light and
// does not know what is in the way. So some of the picks do not go by it (see even_picks).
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

    // How likely a lamp is to be picked.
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

    // The intensity, over the square of the distance, times the cosine of the angle to the
    // normal. A large lamp counts as if it were as high over the surface as its highest point.
    // So it is 0 only for a lamp that is all behind the surface.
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

// A lamp as one place in the scene sees it: a point light. For a point on an object, area
// is that of the patch of surface that the point stands for, as it looks from that place:
// the more it is turned away, the smaller.
struct SeenLamp {
    PointLight light;
    double area = 0.0;  // 0 for a point light, which has no surface.
};

// One point of a lamp's surface, which chance picks, for a place in the scene. The patch
// that the point stands for is 1 / density large, and it shines as its area looks from
// that place. Where the lamp has holes, only its share of the surface is there. Empty if
// the point shows the place its back.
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

// The power heuristic of multiple importance sampling. A lamp can be found in two ways:
// a surface aims at it, or a path runs into it. Each way has a density, which says how
// likely it is to give one direction, for each unit of solid angle. What a way finds
// counts for its share, the square of its density over the sum of both squares. The two
// shares add up to 1, so the lamp counts once, and nearly all of it with the way that is
// far more likely. ours is positive.
double power_heuristic(double ours, double theirs)
{
    const double ratio = theirs / ours;
    return 1.0 / (1.0 + ratio * ratio);
}

// The light of one lamp, by way of a surface. Chance picks the lamp. It stands for all of
// them, so its light counts the more, the less likely it was to be picked.
//
// With shared, a lamp that a path can also run into counts for its share only (see
// power_heuristic). The rest comes with the paths that do run into it.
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

    // A point light sends a surface its intensity over the square of the distance.
    double weight = 1.0 / (chance * distance_squared);
    if (shared && lamp.area > 0.0) {
        // Aiming gives a direction the more often the smaller the patch looks for its
        // distance. The surface has its own density for sending a path that way.
        const double aimed = chance * distance_squared / lamp.area;
        weight *= power_heuristic(aimed, surface.density(to_light));
    }

    // The shadow ray ends at the light, and does not go on to an object behind it.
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

    // How the surface that the path comes from has picked a lamp, if it has aimed at the
    // objects that are lamps, and how likely it was to send the path on this way.
    std::optional<LampChoice> aimed;
    double direction_density = 0.0;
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
        if (hit->front_face && material.is_emissive()) {
            // A lamp that the surface before can aim at is counted there: all of it with
            // PathStrategy::lights, and with mis the share of that way to find it. The rest
            // counts here. That surface aims at this point the more often, the more often it
            // picks this lamp and the smaller the patch around the point looks from there.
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
            aimed.reset();
        } else {
            const Scattering surface(*hit, -ray.direction);

            // No path runs into a point light, so the surface looks for those whatever
            // the strategy. With PathStrategy::lights and mis it looks for the objects
            // that are lamps too.
            const LampChoice choice(scene, aims_at_objects, hit->point, geometric_normal);
            const bool shared = strategy_ == PathStrategy::mis;
            total += share * lit_by_one_lamp(scene, *hit, surface, choice, shared, sampler);
            if (aims_at_objects) {
                aimed = choice;
            }

            // The path goes on in a single direction to stand for all of them. What it
            // finds there counts the more the less likely that direction was: it is
            // divided by the density of the directions around it.
            double density = 0.5 / pi;  // All over the hemisphere.
            if (strategy_ == PathStrategy::uniform) {
                const Vec2 point = sampler.unit_square_point();
                direction = rotate_z_to(surface.normal(),
                                        unit_square_to_hemisphere(point.x, point.y));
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
            direction_density = density;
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
