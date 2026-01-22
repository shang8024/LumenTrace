#pragma once

#include "math/color.h"
#include "math/ray.h"
#include "sampling/rng.h"
#include "scene/scene.h"

#include <memory>
#include <span>
#include <string_view>

namespace lt {

// Decides the colour seen along one ray. Each lighting method is one
// subclass, so a scene can be rendered with any of them.
class Integrator {
public:
    virtual ~Integrator() = default;

    // The light that reaches the ray's origin from the direction it looks in.
    // If it takes chance to find, the numbers come from rng, and the average of
    // many answers is the right one. Several threads can call this at a time.
    virtual Color radiance(const Scene& scene, const Ray& ray, Rng& rng) const = 0;
};

// The surface colour scaled by its ambient reflectance and the scene's
// ambient light. Nothing else in the scene affects a point's colour.
class AmbientIntegrator final : public Integrator {
public:
    Color radiance(const Scene& scene, const Ray& ray, Rng& rng) const override;
};

// Shows the surface normal as a colour. Each component goes from [-1, 1] to
// [0, 1], so a surface facing +x is reddish, +y greenish and +z bluish.
class NormalIntegrator final : public Integrator {
public:
    Color radiance(const Scene& scene, const Ray& ray, Rng& rng) const override;
};

// Ambient light plus diffuse light and highlights from the scene's lamps. See
// direct_lighting.
class PhongIntegrator final : public Integrator {
public:
    Color radiance(const Scene& scene, const Ray& ray, Rng& rng) const override;
};

// Phong shading plus mirrors and glass, as in Whitted's ray tracer. A ray that
// hits a mirror goes on to what the mirror shows. At a glass surface it splits in
// two, one part reflected and one refracted.
class WhittedIntegrator final : public Integrator {
public:
    // max_depth is how many mirrors and glass surfaces in a row a ray can go on
    // from. The next one is shaded as if it were neither. Must not be negative.
    explicit WhittedIntegrator(int max_depth);

    Color radiance(const Scene& scene, const Ray& ray, Rng& rng) const override;

private:
    int max_depth_;
};

// Settings that only some integrators use.
struct IntegratorOptions {
    int max_depth = 5;  // See WhittedIntegrator.
};

// The names make_integrator accepts.
std::span<const std::string_view> integrator_names();

// Throws std::invalid_argument for a name that is not in integrator_names().
std::unique_ptr<Integrator> make_integrator(std::string_view name,
                                            const IntegratorOptions& options = {});

}  // namespace lt
