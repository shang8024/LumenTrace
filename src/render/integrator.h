#pragma once

#include "core/ray.h"
#include "core/sampler.h"
#include "core/vec.h"
#include "scene/scene.h"

#include <memory>
#include <span>
#include <string_view>

namespace lt {

enum class PathStrategy {
    uniform,  // Uniform hemisphere sampling.
    cosine,   // Cosine-weighted diffuse sampling and a Phong lobe for highlights.
    lights,   // As cosine, with direct emitter sampling.
    mis,      // Combine direct emitter and BSDF samples for area lights.
};

std::span<const std::string_view> path_strategy_names();

PathStrategy parse_path_strategy(std::string_view name);

struct IntegratorOptions {
    // Non-negative bounce limit: mirror/glass interactions in Whitted, all surfaces in path tracing.
    int max_depth = 5;

    // Whitted samples per area light. Must be a positive square.
    int light_samples = 16;

    PathStrategy path_strategy = PathStrategy::mis;
};

class Integrator {
public:
    virtual ~Integrator() = default;

    // Returns radiance along the ray. Implementations must support concurrent calls.
    virtual Color radiance(const Scene& scene, const Ray& ray, Sampler& sampler) const = 0;
};

class AmbientIntegrator final : public Integrator {
public:
    Color radiance(const Scene& scene, const Ray& ray, Sampler& sampler) const override;
};

// Encode the shading normal from [-1, 1] as RGB in [0, 1].
class NormalIntegrator final : public Integrator {
public:
    Color radiance(const Scene& scene, const Ray& ray, Sampler& sampler) const override;
};

// Whitted ray tracing with Phong shading. Zero depth disables reflection and refraction.
class WhittedIntegrator final : public Integrator {
public:
    explicit WhittedIntegrator(int max_depth,
                               int light_samples = IntegratorOptions{}.light_samples);

    Color radiance(const Scene& scene, const Ray& ray, Sampler& sampler) const override;

private:
    Color trace(const Scene& scene, const Ray& ray, int bounces_left, Sampler& sampler) const;

    Color shade_hit(const Hit& hit, const Scene& scene, const Ray& ray, int bounces_left,
                    Sampler& sampler) const;

    int max_depth_;
    int light_samples_;
};

// Monte Carlo path tracing with direct light sampling, MIS and Russian roulette.
// Emission, point lights and the environment contribute to radiance.
class PathIntegrator final : public Integrator {
public:
    explicit PathIntegrator(int max_depth,
                            PathStrategy strategy = IntegratorOptions{}.path_strategy);

    Color radiance(const Scene& scene, const Ray& ray, Sampler& sampler) const override;

private:
    int max_depth_;
    PathStrategy strategy_;
};

std::span<const std::string_view> integrator_names();

// Throws std::invalid_argument for a name that is not in integrator_names().
std::unique_ptr<Integrator> make_integrator(std::string_view name,
                                            const IntegratorOptions& options = {});

// Phong lighting at a scene hit, including emission and shadows.
// to_viewer is unit length. light_samples is a positive square number.
Color direct_lighting(const Scene& scene, const Hit& hit, Vec3 to_viewer, int light_samples,
                      Sampler& sampler);

}  // namespace lt
