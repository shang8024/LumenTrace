#pragma once

#include "utils.h"

#include <optional>

struct Rgb {
    double r;
    double g;
    double b;
};

struct Material {
    Rgb color{1.0, 1.0, 1.0};
    double ambient = 1.0;
};

struct Hit {
    double t;  // Parameter in origin + direction * t.
};

class Object3D {
public:
    virtual ~Object3D() = default;

    const Material& material() const { return material_; }

    // Return the nearest hit with t_min < t < t_max.
    virtual std::optional<Hit> intersect(const Ray& ray, double t_min, double t_max) const = 0;

protected:
    Object3D(const AffineTransform& transform, Material material);
    Ray local_ray(const Ray& ray) const;

private:
    AffineTransform transform_;
    Material material_;
};

class Sphere final : public Object3D {
public:
    Sphere(Vec3 center, double radius, Material material = {});
    explicit Sphere(const AffineTransform& transform, Material material = {});

    std::optional<Hit> intersect(const Ray& ray, double t_min, double t_max) const override;
};

class Plane final : public Object3D {
public:
    explicit Plane(const AffineTransform& transform, Material material = {});
    std::optional<Hit> intersect(const Ray& ray, double t_min, double t_max) const override;
};
