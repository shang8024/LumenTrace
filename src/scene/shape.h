#pragma once

#include "core/box.h"
#include "core/ray.h"
#include "core/transform.h"
#include "core/vec.h"

#include <optional>

namespace lt {

struct Material;
class Shape;

// Where a ray meets a surface, in world space.
struct Hit {
    double t = 0.0;  // Ray parameter of the hit.
    Vec3 point;
    Vec3 geometric_normal;   // Unit length, pointing out of the surface.
    bool front_face = true;  // False when the ray arrives from the inside.

    // The place in a texture that covers the surface. x runs from 0 at the texture's
    // left edge to 1 at its right, and y from 0 at the bottom to 1 at the top.
    Vec2 uv{};

    // The directions along the surface in which uv.x and uv.y grow. Any non-zero length.
    Vec3 tangent_u{};
    Vec3 tangent_v{};

    // The unit normal that lighting uses. It differs from the geometric one where the
    // surface is to look rounder or rougher, and it can then face away from the ray.
    Vec3 shading_normal{};

    // Set by Scene::closest_hit. A shape leaves it empty.
    const Material* material = nullptr;

    // The shape that the hit is on.
    const Shape* shape = nullptr;

    // The normals as they are on the side that the ray arrives from.
    Vec3 facing_geometric_normal() const
    {
        return front_face ? geometric_normal : -geometric_normal;
    }
    Vec3 facing_shading_normal() const { return front_face ? shading_normal : -shading_normal; }
};

// Where a ray crosses a surface. This is all it takes to find the nearest of many
// crossings. Shape::hit_at then works out the rest for that one.
struct Crossing {
    double t = 0.0;  // Ray parameter.
    int part = 0;    // Which part of the surface, for a shape that has several.
};

// A point of a surface, in world space.
struct SurfacePoint {
    Vec3 point;
    Vec3 normal;  // Unit length, pointing out of the surface.
    Vec2 uv;      // As in Hit.

    // For a point from Shape::sample_surface: how close together such points are here
    // when u and v are spread evenly. It is the share of them that falls on a small patch
    // around the point, divided by the area of the patch.
    double density = 0.0;
};

// A surface defined in its own object space and placed by a transform. A subclass
// describes only the canonical shape, such as a unit sphere. The base class moves rays
// in and results out, so every shape handles scale, rotation and shear the same way.
class Shape {
public:
    explicit Shape(const Transform& object_to_world);
    virtual ~Shape() = default;

    // The nearest crossing with t_min < t < t_max.
    std::optional<Crossing> find_crossing(const Ray& ray, double t_min, double t_max) const;

    // The full hit at a crossing of this ray.
    Hit hit_at(const Ray& ray, const Crossing& crossing) const;

    // find_crossing and hit_at in one.
    std::optional<Hit> intersect(const Ray& ray, double t_min, double t_max) const;

    // A box in world space that just holds the shape. It is larger by a rounding margin, so
    // that every hit is inside.
    Box bounds() const;

    // The surface point for u and v from 0 to 1. Equal steps cover equal areas in object
    // space, and all of the surface is covered. Empty for a shape that cannot be sampled,
    // and so cannot be a light.
    std::optional<SurfacePoint> sample_surface(double u, double v) const;

    // Whether sample_surface gives points.
    bool can_be_sampled() const { return local_area() > 0.0; }

    // SurfacePoint::density at a hit on this shape: how close together the points of
    // sample_surface are there. 0 for a shape that cannot be sampled.
    double sample_density(const Hit& hit) const;

protected:
    // What the surface is like at a point, in object space.
    struct LocalSurface {
        Vec3 geometric_normal;  // Outward, any non-zero length.
        Vec2 uv;
        Vec3 tangent_u;  // As in Hit.
        Vec3 tangent_v;
        std::optional<Vec3> shading_normal{};  // If it is another one. Any non-zero length.
    };

    // The nearest crossing of a ray in object space.
    virtual std::optional<Crossing> find_local_crossing(const Ray& ray, double t_min,
                                                        double t_max) const = 0;

    // part is Crossing::part.
    virtual LocalSurface local_surface_at(Vec3 point, int part) const = 0;

    // How far the shape reaches in a direction of object space, of any length: the largest
    // dot product of the direction and a point of the shape.
    virtual double local_reach(Vec3 direction) const = 0;

    // As sample_surface, in object space. The normal has any non-zero length, and the
    // density is left for sample_surface to work out. A shape that has this has
    // local_area too.
    virtual std::optional<SurfacePoint> sample_local_surface(double u, double v) const;

    // The area in object space of the surface that sample_local_surface covers. 0 for a
    // shape that cannot be sampled.
    virtual double local_area() const;

private:
    // How close together the points of sample_surface are where the surface has this
    // normal in object space, of any non-zero length.
    double density_where(Vec3 local_normal) const;

    Transform object_to_world_;
};

// A unit sphere at the object-space origin. A transform turns it into any ellipsoid. A
// texture covers it like a map of the world, with the poles on the y axis.
class Sphere final : public Shape {
public:
    using Shape::Shape;

    // The radius must be positive.
    Sphere(Vec3 center, double radius);

protected:
    std::optional<Crossing> find_local_crossing(const Ray& ray, double t_min,
                                                double t_max) const override;
    LocalSurface local_surface_at(Vec3 point, int part) const override;
    double local_reach(Vec3 direction) const override;
    std::optional<SurfacePoint> sample_local_surface(double u, double v) const override;
    double local_area() const override;
};

// A square in the object-space plane z = 0, spanning [-1, 1] on x and y, with its front
// at +z. A transform turns it into any parallelogram. A texture covers it once.
class Quad final : public Shape {
public:
    using Shape::Shape;

protected:
    std::optional<Crossing> find_local_crossing(const Ray& ray, double t_min,
                                                double t_max) const override;
    LocalSurface local_surface_at(Vec3 point, int part) const override;
    double local_reach(Vec3 direction) const override;
    std::optional<SurfacePoint> sample_local_surface(double u, double v) const override;
    double local_area() const override;
};

// A closed cylinder of radius 1 around the object-space y axis, with flat caps
// at y = -1 and y = 1. A texture goes around the wall once and covers the square
// around each cap. On the top cap its upper edge is at -z, on the bottom at +z.
class Cylinder final : public Shape {
public:
    using Shape::Shape;

protected:
    std::optional<Crossing> find_local_crossing(const Ray& ray, double t_min,
                                                double t_max) const override;
    LocalSurface local_surface_at(Vec3 point, int part) const override;
    double local_reach(Vec3 direction) const override;
    std::optional<SurfacePoint> sample_local_surface(double u, double v) const override;
    double local_area() const override;
};

}  // namespace lt
