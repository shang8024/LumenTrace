#pragma once

#include "utils.h"

#include <optional>

struct Hit {
    double t;  // Parameter in origin + direction * t.
};

class Object3D {
public:
    virtual ~Object3D() = default;

    // Return the nearest hit with t_min < t < t_max.
    virtual std::optional<Hit> intersect(const Ray& ray, double t_min, double t_max) const = 0;
};

class Sphere final : public Object3D {
public:
    Sphere(Vec3 center, double radius);

    std::optional<Hit> intersect(const Ray& ray, double t_min, double t_max) const override;

private:
    Vec3 center_;
    double radius_;
};
