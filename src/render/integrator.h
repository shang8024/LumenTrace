#pragma once

#include "math/color.h"
#include "math/ray.h"
#include "sampling/sampler.h"
#include "scene/scene.h"

#include <memory>
#include <span>
#include <string_view>

namespace lt {

// Settings that only some integrators use.
struct IntegratorOptions {
    // How many mirrors and glass surfaces in a row a ray can go on from. The next one
    // is shaded as if it were neither. Must not be negative.
    int max_depth = 5;

    // From how many places on it an area light lights a point. Must be a square
    // number.
    int light_samples = 16;
};

// Decides the colour seen along one ray. Each lighting method is one
// subclass, so a scene can be rendered with any of them.
class Integrator {
public:
    virtual ~Integrator() = default;

    // The light that reaches the ray's origin from the direction it looks in.
    // sampler chooses what to sample, such as the places on an area light. Several
    // threads can call this at a time.
    virtual Color radiance(const Scene& scene, const Ray& ray, Sampler& sampler) const = 0;
};

// The surface colour scaled by its ambient reflectance and the scene's
// ambient light. Nothing else in the scene affects a point's colour.
class AmbientIntegrator final : public Integrator {
public:
    Color radiance(const Scene& scene, const Ray& ray, Sampler& sampler) const override;
};

// Shows the surface normal as a colour. Each component goes from [-1, 1] to
// [0, 1], so a surface facing +x is reddish, +y greenish and +z bluish.
class NormalIntegrator final : public Integrator {
public:
    Color radiance(const Scene& scene, const Ray& ray, Sampler& sampler) const override;
};

// Ambient light plus diffuse light and highlights from the scene's lamps. See
// direct_lighting.
class PhongIntegrator final : public Integrator {
public:
    // See IntegratorOptions.
    explicit PhongIntegrator(int light_samples = IntegratorOptions{}.light_samples);

    Color radiance(const Scene& scene, const Ray& ray, Sampler& sampler) const override;

private:
    int light_samples_;
};

// Phong shading plus mirrors and glass, as in Whitted's ray tracer. A ray that
// hits a mirror goes on to what the mirror shows. At a glass surface it splits in
// two, one part reflected and one refracted.
class WhittedIntegrator final : public Integrator {
public:
    // See IntegratorOptions.
    explicit WhittedIntegrator(int max_depth,
                               int light_samples = IntegratorOptions{}.light_samples);

    Color radiance(const Scene& scene, const Ray& ray, Sampler& sampler) const override;

private:
    // What a ray sees. It can still go on from bounces_left mirrors and glass surfaces.
    Color trace(const Scene& scene, const Ray& ray, int bounces_left, Sampler& sampler) const;

    // What it sees where it hits a surface.
    Color trace_from(const SceneHit& scene_hit, const Scene& scene, const Ray& ray,
                     int bounces_left, Sampler& sampler) const;

    int max_depth_;
    int light_samples_;
};

// The names make_integrator accepts.
std::span<const std::string_view> integrator_names();

// Throws std::invalid_argument for a name that is not in integrator_names().
std::unique_ptr<Integrator> make_integrator(std::string_view name,
                                            const IntegratorOptions& options = {});

}  // namespace lt
