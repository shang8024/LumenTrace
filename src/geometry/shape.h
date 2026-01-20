#pragma once

#include "math/ray.h"
#include "math/transform.h"
#include "math/uv.h"
#include "math/vec3.h"

#include <optional>

namespace lt {

// Where a ray meets a surface, in world space.
struct Hit {
    double t = 0.0;  // Ray parameter of the hit.
    Vec3 point;
    Vec3 normal;  // Unit length, pointing out of the surface.
    bool front_face = true;  // False when the ray arrives from the inside.
    Uv uv{};
};

// A surface defined in its own object space and placed by a transform.
//
// A subclass only describes the canonical shape, such as a unit sphere. The
// base class moves the ray into object space and moves the result back, so
// every shape handles scale, rotation and shear the same way.
class Shape {
public:
    virtual ~Shape() = default;

    // The nearest hit with t_min < t < t_max.
    std::optional<Hit> intersect(const Ray& ray, double t_min, double t_max) const;

protected:
    struct LocalHit {
        double t = 0.0;
        Vec3 normal;  // Object space, outward, any non-zero length.
        Uv uv;
    };

    explicit Shape(const Transform& object_to_world);

    virtual std::optional<LocalHit> intersect_local(const Ray& ray, double t_min,
                                                    double t_max) const = 0;

private:
    Transform object_to_world_;
};

}  // namespace lt
