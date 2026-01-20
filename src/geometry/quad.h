#pragma once

#include "geometry/shape.h"

namespace lt {

// A flat square in the object-space plane z = 0, spanning [-1, 1] on x and y.
// Its front faces +z. A transform turns it into any parallelogram. A picture
// covers it once.
class Quad final : public Shape {
public:
    explicit Quad(const Transform& object_to_world);

protected:
    std::optional<LocalHit> intersect_local(const Ray& ray, double t_min,
                                            double t_max) const override;
};

}  // namespace lt
