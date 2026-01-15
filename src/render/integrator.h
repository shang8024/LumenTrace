#pragma once

#include "math/color.h"
#include "math/ray.h"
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
    virtual Color radiance(const Scene& scene, const Ray& ray) const = 0;
};

// The surface colour scaled by its ambient reflectance and the scene's
// ambient light. Nothing else in the scene affects a point's colour.
class AmbientIntegrator final : public Integrator {
public:
    Color radiance(const Scene& scene, const Ray& ray) const override;
};

// Shows the surface normal as a colour. Each component goes from [-1, 1] to
// [0, 1], so a surface facing +x is reddish, +y greenish and +z bluish.
class NormalIntegrator final : public Integrator {
public:
    Color radiance(const Scene& scene, const Ray& ray) const override;
};

// Ambient light plus diffuse light and highlights from the scene's lamps. See
// direct_lighting.
class PhongIntegrator final : public Integrator {
public:
    Color radiance(const Scene& scene, const Ray& ray) const override;
};

// The names make_integrator accepts.
std::span<const std::string_view> integrator_names();

// Throws std::invalid_argument for a name that is not in integrator_names().
std::unique_ptr<Integrator> make_integrator(std::string_view name);

}  // namespace lt
