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

// Monte Carlo path tracing with direct light sampling, MIS and Russian roulette.
// Emission, point lights and the environment contribute to radiance.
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

// Phong lighting at a scene hit, including emission and shadows.
// to_viewer is unit length. light_samples is a positive square number.
Color direct_lighting(const Scene& scene, const Hit& hit, Vec3 to_viewer, int light_samples,
                      Sampler& sampler);

}  // namespace lt
