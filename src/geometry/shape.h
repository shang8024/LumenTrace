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

    // The directions along the surface in which u and v grow. Their length means
    // nothing, but it is not 0.
    Vec3 along_u{};
    Vec3 along_v{};

    // Light treats the surface as if this were its normal. Where it is not, the surface
    // looks rounder or rougher than it is. Unit length. The ray arrives from the same
    // side of it as of the surface.
    Vec3 shading_normal{};

    // Change the shading normal. If the ray of the hit would arrive from the wrong side
    // of the new one, it is turned as far as it has to be.
    void set_shading_normal(Vec3 unit_normal, const Ray& ray);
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
        Vec3 along_u;  // As in Hit, but in object space.
        Vec3 along_v;
        std::optional<Vec3> shading_normal{};  // If it is another one. Any non-zero length.
    };

    explicit Shape(const Transform& object_to_world);

    virtual std::optional<LocalHit> intersect_local(const Ray& ray, double t_min,
                                                    double t_max) const = 0;

private:
    Transform object_to_world_;
};

}  // namespace lt
