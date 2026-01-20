#pragma once

#include "geometry/shape.h"

namespace lt {

// A closed cylinder of radius 1 around the object-space y axis, with flat caps
// at y = -1 and y = 1. A picture goes around the wall once and covers the square
// around each cap. On the top cap its upper edge is at -z, on the bottom at +z.
class Cylinder final : public Shape {
public:
    explicit Cylinder(const Transform& object_to_world);

protected:
    std::optional<LocalHit> intersect_local(const Ray& ray, double t_min,
                                            double t_max) const override;
};

}  // namespace lt
