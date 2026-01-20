#pragma once

#include "geometry/shape.h"

namespace lt {

// A unit sphere at the object-space origin. A transform turns it into any
// ellipsoid. A picture covers it like a map of the world, with a pole at each
// end of the y axis.
class Sphere final : public Shape {
public:
    // The radius must be positive.
    Sphere(Vec3 center, double radius);
    explicit Sphere(const Transform& object_to_world);

protected:
    std::optional<LocalHit> intersect_local(const Ray& ray, double t_min,
                                            double t_max) const override;
};

}  // namespace lt
