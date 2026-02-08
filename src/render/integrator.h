#pragma once

#include "core/ray.h"
#include "core/sampler.h"
#include "core/vec.h"
#include "scene/scene.h"

#include <memory>
#include <span>
#include <string_view>

namespace lt {

// How the path tracer looks for light from a surface that scatters it. Each gives the same
// picture with enough samples. The later ones need fewer.
enum class PathStrategy {
    uniform,  // The path goes on in any direction over the surface, each as likely.
    cosine,   // More often near the normal, from where a surface gets more light, and
              // near the mirror direction for a highlight.
    lights,   // As cosine, and the surface also looks straight at a lamp, so that the
              // path need not run into one by chance.
    mis,      // As lights, but a lamp also counts when the path runs into it. Each of the
              // two ways to find it counts the more, the likelier it was to find it
              // (multiple importance sampling).
};

// The names parse_path_strategy accepts, in the order of the strategies.
std::span<const std::string_view> path_strategy_names();

// Throws std::invalid_argument for a name that is not in path_strategy_names().
PathStrategy parse_path_strategy(std::string_view name);

// Settings that only some integrators use.
struct IntegratorOptions {
    // How many mirrors and glass surfaces in a row a ray can go on from. The next one
    // is shaded as if it were neither. For the path tracer, how many surfaces of any kind
    // a path can bounce off. Must not be negative.
    int max_depth = 5;

    // How many places on an area light light a point. Must be a square number.
    int light_samples = 16;

    // For the path tracer.
    PathStrategy path_strategy = PathStrategy::mis;
};

// Decides the colour seen along one ray. Each lighting method is one
// subclass, so a scene can be rendered with any of them.
class Integrator {
public:
    virtual ~Integrator() = default;

    // The light that arrives along the ray. sampler chooses what to sample, such as the
    // places on an area light. Several threads can call this at a time.
    virtual Color radiance(const Scene& scene, const Ray& ray, Sampler& sampler) const = 0;
};

// The surface colour scaled by its ambient reflectance and the scene's
// ambient light. Nothing else in the scene affects a point's colour.
class AmbientIntegrator final : public Integrator {
public:
    Color radiance(const Scene& scene, const Ray& ray, Sampler& sampler) const override;
};

// Shows the shading normal as a colour. Each component goes from [-1, 1] to
// [0, 1], so a surface facing +x is reddish, +y greenish and +z bluish.
class NormalIntegrator final : public Integrator {
public:
    Color radiance(const Scene& scene, const Ray& ray, Sampler& sampler) const override;
};

// Phong shading (see direct_lighting) plus mirrors and glass, as in Whitted's ray tracer.
// A ray goes on from a mirror to what it shows, and splits into a reflected and a
// refracted part at glass. A max_depth of 0 turns mirrors and glass off.
class WhittedIntegrator final : public Integrator {
public:
    explicit WhittedIntegrator(int max_depth,
                               int light_samples = IntegratorOptions{}.light_samples);

    Color radiance(const Scene& scene, const Ray& ray, Sampler& sampler) const override;

private:
    // What a ray sees. It can still go on from bounces_left mirrors and glass surfaces.
    Color trace(const Scene& scene, const Ray& ray, int bounces_left, Sampler& sampler) const;

    // What it sees where it hits a surface.
    Color shade_hit(const Hit& hit, const Scene& scene, const Ray& ray, int bounces_left,
                    Sampler& sampler) const;

    int max_depth_;
    int light_samples_;
};

// Path tracing. A path goes from the viewer to a surface and bounces off it in a
// direction that chance decides, again and again, and brings back the light of whatever
// it finds on the way. So surfaces light each other, which the other integrators leave
// out. Each call follows one path, and a pixel is the mean of many.
//
// Light comes from the fronts of surfaces that give it off, from point lights and from
// the background, which is all around the scene. The intensity of a point light is its
// power for each unit of solid angle, so it lights a surface less the farther away it is,
// by the square of the distance. Ambient light is not used: it stands in for the light
// that surfaces send each other.
//
// Chance decides which share of a surface a path meets. Its mirror share
// (Material::reflectivity) sends the path on as a mirror does. Its glass share
// (Material::transparency) reflects it as often as Fresnel's equations say and lets it
// through otherwise, and the glass dims the light by its colour. The rest scatters light
// evenly, in the surface colour (Material::diffuse), and has a highlight around the
// direction in which a mirror would send the light (Material::specular and shininess).
// Where the surface has a hole, a path goes through.
//
// No path runs into a point light. So each surface that scatters a path looks straight at
// one of them, and counts it for all of them, unless something is in the way. Chance picks
// it, and the brighter a light seems to make the surface, the more often. With
// PathStrategy::lights the objects that give off light are among those it picks from, if
// their shapes can be sampled. The light of such an object then counts there, and not again
// when the path runs into the object next.
//
// Aiming works well for a small lamp, which few paths run into. It works badly for a lamp
// that is close by or that a narrow highlight shows: there a path that runs into the lamp
// does better. PathStrategy::mis uses both and shares the lamp's light between them by
// the power heuristic, so that each counts where it is the better one.
//
// After three bounces chance ends a path, the sooner the less light it has left to bring
// (Russian roulette). The paths that go on count for more, so the mean is the same as
// without it, and a high max_depth costs little.
class PathIntegrator final : public Integrator {
public:
    // max_depth is how many surfaces a path can bounce off. Must not be negative.
    explicit PathIntegrator(int max_depth,
                            PathStrategy strategy = IntegratorOptions{}.path_strategy);

    Color radiance(const Scene& scene, const Ray& ray, Sampler& sampler) const override;

private:
    int max_depth_;
    PathStrategy strategy_;
};

// The names make_integrator accepts.
std::span<const std::string_view> integrator_names();

// Throws std::invalid_argument for a name that is not in integrator_names().
std::unique_ptr<Integrator> make_integrator(std::string_view name,
                                            const IntegratorOptions& options = {});

// The light that leaves a hit point toward the viewer, by the Phong model: ambient light,
// what the surface gives off, and each lamp that nothing hides. The hit comes from
// Scene::closest_hit, and to_viewer has unit length. The side the viewer sees is the side
// that is lit. Every object that gives off light and whose shape can be sampled is an
// area light, sampled at light_samples places (a square number) that sampler chooses.
Color direct_lighting(const Scene& scene, const Hit& hit, Vec3 to_viewer, int light_samples,
                      Sampler& sampler);

}  // namespace lt
