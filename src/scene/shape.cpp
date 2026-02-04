#include "scene/shape.h"

#include "core/sampler.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <numbers>
#include <stdexcept>

namespace lt {
namespace {

// The u of a texture wrapped around the y axis. Its middle is at +z, and its
// edges meet at -z.
double cylindrical_u(double x, double z)
{
    return 0.5 + std::atan2(x, z) / (2.0 * std::numbers::pi);
}

Transform sphere_transform(Vec3 center, double radius)
{
    if (!(radius > 0.0)) {
        throw std::invalid_argument("Sphere radius must be positive");
    }
    return Transform::translate(center) * Transform::scale(radius);
}

// The values of t for which a ray is inside something.
struct Interval {
    double enter;
    double leave;
};

// Between the roots of a t^2 + 2 half_b t + c = 0, if it has any. a is not 0.
std::optional<Interval> between_roots(double a, double half_b, double c)
{
    const double discriminant = half_b * half_b - a * c;
    if (discriminant < 0.0) {
        return std::nullopt;
    }

    const double root = std::sqrt(discriminant);
    return Interval{(-half_b - root) / a, (-half_b + root) / a};
}

// Inside the round wall of a cylinder, as if it went on forever: x^2 + z^2 <= 1.
std::optional<Interval> wall_interval(const Ray& ray)
{
    const double a = ray.direction.x * ray.direction.x + ray.direction.z * ray.direction.z;
    const double half_b = ray.origin.x * ray.direction.x + ray.origin.z * ray.direction.z;
    const double c = ray.origin.x * ray.origin.x + ray.origin.z * ray.origin.z - 1.0;

    // A ray along the axis never crosses the wall.
    if (a == 0.0) {
        return c <= 0.0 ? std::optional{Interval{-infinity, infinity}} : std::nullopt;
    }
    return between_roots(a, half_b, c);
}

// Between the planes of the two caps of a cylinder: -1 <= y <= 1.
std::optional<Interval> cap_interval(const Ray& ray)
{
    // A ray along the planes never crosses them.
    if (ray.direction.y == 0.0) {
        return std::abs(ray.origin.y) <= 1.0 ? std::optional{Interval{-infinity, infinity}}
                                             : std::nullopt;
    }

    const double bottom = (-1.0 - ray.origin.y) / ray.direction.y;
    const double top = (1.0 - ray.origin.y) / ray.direction.y;
    return Interval{std::min(bottom, top), std::max(bottom, top)};
}

}  // namespace

Shape::Shape(const Transform& object_to_world)
    : object_to_world_(object_to_world)
{
}

std::optional<Crossing> Shape::find_crossing(const Ray& ray, double t_min, double t_max) const
{
    return find_local_crossing(object_to_world_.ray_to_local(ray), t_min, t_max);
}

Hit Shape::hit_at(const Ray& ray, const Crossing& crossing) const
{
    const Vec3 local_point = object_to_world_.ray_to_local(ray).at(crossing.t);
    const LocalSurface surface = local_surface_at(local_point, crossing.part);

    const Vec3 normal = normalized(object_to_world_.normal_to_world(surface.geometric_normal));
    Hit hit{
        .t = crossing.t,
        .point = ray.at(crossing.t),
        .geometric_normal = normal,
        .front_face = dot(ray.direction, normal) < 0.0,
        .uv = surface.uv,
        .tangent_u = object_to_world_.vector_to_world(surface.tangent_u),
        .tangent_v = object_to_world_.vector_to_world(surface.tangent_v),
        .shading_normal = normal,
        .shape = this,
    };
    if (const std::optional<Vec3> other_normal = surface.shading_normal) {
        hit.shading_normal = normalized(object_to_world_.normal_to_world(*other_normal));
    }
    return hit;
}

std::optional<Hit> Shape::intersect(const Ray& ray, double t_min, double t_max) const
{
    const std::optional<Crossing> crossing = find_crossing(ray, t_min, t_max);
    return crossing ? std::optional{hit_at(ray, *crossing)} : std::nullopt;
}

Box Shape::bounds() const
{
    // A point of the shape is as far along an axis of the world as the object's origin,
    // plus the dot product of its place in object space and a vector that stands for the
    // axis there.
    const Vec3 origin = object_to_world_.point_to_world({0.0, 0.0, 0.0});
    const Vec3 x_axis = object_to_world_.normal_to_local({1.0, 0.0, 0.0});
    const Vec3 y_axis = object_to_world_.normal_to_local({0.0, 1.0, 0.0});
    const Vec3 z_axis = object_to_world_.normal_to_local({0.0, 0.0, 1.0});
    const Vec3 low =
        origin - Vec3{local_reach(-x_axis), local_reach(-y_axis), local_reach(-z_axis)};
    const Vec3 high =
        origin + Vec3{local_reach(x_axis), local_reach(y_axis), local_reach(z_axis)};

    const double margin = std::max(rounding_margin(low), rounding_margin(high));
    const Vec3 margins{margin, margin, margin};
    return {low - margins, high + margins};
}

std::optional<SurfacePoint> Shape::sample_surface(double u, double v) const
{
    std::optional<SurfacePoint> sample = sample_local_surface(u, v);
    if (sample) {
        sample->density = density_where(sample->normal);
        sample->point = object_to_world_.point_to_world(sample->point);
        sample->normal = normalized(object_to_world_.normal_to_world(sample->normal));
    }
    return sample;
}

double Shape::sample_density(const Hit& hit) const
{
    return can_be_sampled()
               ? density_where(object_to_world_.normal_to_local(hit.geometric_normal))
               : 0.0;
}

std::optional<SurfacePoint> Shape::sample_local_surface(double, double) const
{
    return std::nullopt;
}

double Shape::local_area() const
{
    return 0.0;
}

double Shape::density_where(Vec3 local_normal) const
{
    // In object space the samples are spread evenly. A small square on the surface is a
    // parallelogram in world space, and the samples on it are as much farther apart as
    // it is larger.
    const Vec3 normal = normalized(local_normal);
    const Vec3 across = object_to_world_.vector_to_world(rotate_z_to(normal, {1.0, 0.0, 0.0}));
    const Vec3 along = object_to_world_.vector_to_world(rotate_z_to(normal, {0.0, 1.0, 0.0}));
    return 1.0 / (local_area() * length(cross(across, along)));
}

Sphere::Sphere(Vec3 center, double radius)
    : Shape(sphere_transform(center, radius))
{
}

std::optional<Crossing> Sphere::find_local_crossing(const Ray& ray, double t_min,
                                                    double t_max) const
{
    // Solve |origin + direction * t|^2 = 1 for t.
    const double a = dot(ray.direction, ray.direction);
    const double half_b = dot(ray.origin, ray.direction);
    const double c = dot(ray.origin, ray.origin) - 1.0;
    const std::optional<Interval> inside = a == 0.0 ? std::nullopt : between_roots(a, half_b, c);
    if (!inside) {
        return std::nullopt;
    }

    // Check the nearer root first. A ray that starts inside uses the exit root.
    for (const double t : {inside->enter, inside->leave}) {
        if (t > t_min && t < t_max) {
            return Crossing{.t = t};
        }
    }

    return std::nullopt;
}

Shape::LocalSurface Sphere::local_surface_at(Vec3 point, int) const
{
    // The way out from the y axis. A pole is on the axis, where any will do.
    const double from_axis = std::sqrt(point.x * point.x + point.z * point.z);
    const double out_x = from_axis > 0.0 ? point.x / from_axis : 0.0;
    const double out_z = from_axis > 0.0 ? point.z / from_axis : 1.0;

    // On a unit sphere the outward normal is the point itself.
    return {
        .geometric_normal = point,
        .uv = {cylindrical_u(point.x, point.z),
               0.5 + std::atan2(point.y, from_axis) / std::numbers::pi},
        .tangent_u = {out_z, 0.0, -out_x},
        .tangent_v = {-point.y * out_x, from_axis, -point.y * out_z},
    };
}

double Sphere::local_reach(Vec3 direction) const
{
    return length(direction);
}

std::optional<SurfacePoint> Sphere::sample_local_surface(double u, double v) const
{
    // A band around a sphere is as large as it is high, as Archimedes found. So equal
    // steps up the y axis cover equal areas. u goes around the axis as a texture does.
    const double y = 2.0 * v - 1.0;
    const double from_axis = std::sqrt(std::max(0.0, 1.0 - y * y));
    const double angle = 2.0 * std::numbers::pi * (u - 0.5);
    const Vec3 point{from_axis * std::sin(angle), y, from_axis * std::cos(angle)};
    return SurfacePoint{.point = point, .normal = point, .uv = local_surface_at(point, 0).uv};
}

double Sphere::local_area() const
{
    return 4.0 * std::numbers::pi;
}

std::optional<Crossing> Quad::find_local_crossing(const Ray& ray, double t_min,
                                                  double t_max) const
{
    // A ray parallel to the plane never crosses it.
    if (ray.direction.z == 0.0) {
        return std::nullopt;
    }

    const double t = -ray.origin.z / ray.direction.z;
    if (!(t > t_min && t < t_max)) {
        return std::nullopt;
    }

    // The edges belong to the square.
    const Vec3 point = ray.at(t);
    if (std::abs(point.x) > 1.0 || std::abs(point.y) > 1.0) {
        return std::nullopt;
    }

    return Crossing{.t = t};
}

Shape::LocalSurface Quad::local_surface_at(Vec3 point, int) const
{
    return {
        .geometric_normal = {0.0, 0.0, 1.0},
        .uv = {0.5 * (point.x + 1.0), 0.5 * (point.y + 1.0)},
        .tangent_u = {1.0, 0.0, 0.0},
        .tangent_v = {0.0, 1.0, 0.0},
    };
}

double Quad::local_reach(Vec3 direction) const
{
    // To one of the corners.
    return std::abs(direction.x) + std::abs(direction.y);
}

std::optional<SurfacePoint> Quad::sample_local_surface(double u, double v) const
{
    return SurfacePoint{.point = {2.0 * u - 1.0, 2.0 * v - 1.0, 0.0},
                        .normal = {0.0, 0.0, 1.0},
                        .uv = {u, v}};
}

double Quad::local_area() const
{
    return 4.0;
}

std::optional<Crossing> Cylinder::find_local_crossing(const Ray& ray, double t_min,
                                                      double t_max) const
{
    // The ray is inside the cylinder while it is both inside the wall and
    // between the caps. Wall and caps share this one test, so no ray can slip
    // through the rim where they meet.
    const std::optional<Interval> wall = wall_interval(ray);
    const std::optional<Interval> caps = cap_interval(ray);
    if (!wall || !caps) {
        return std::nullopt;
    }

    const double enter = std::max(wall->enter, caps->enter);
    const double leave = std::min(wall->leave, caps->leave);
    if (enter > leave) {
        return std::nullopt;
    }

    // Part 0 is the wall, and the others are the caps at y = 1 and y = -1. A hit on the
    // rim belongs to the wall.
    const int far_cap = ray.direction.y > 0.0 ? 1 : -1;
    if (enter > t_min && enter < t_max) {
        return Crossing{.t = enter, .part = wall->enter >= caps->enter ? 0 : -far_cap};
    }
    if (leave > t_min && leave < t_max) {
        return Crossing{.t = leave, .part = wall->leave <= caps->leave ? 0 : far_cap};
    }

    return std::nullopt;
}

Shape::LocalSurface Cylinder::local_surface_at(Vec3 point, int part) const
{
    if (part == 0) {
        return {
            .geometric_normal = {point.x, 0.0, point.z},
            .uv = {cylindrical_u(point.x, point.z), 0.5 * (point.y + 1.0)},
            .tangent_u = {point.z, 0.0, -point.x},
            .tangent_v = {0.0, 1.0, 0.0},
        };
    }

    const double y = part;
    return {
        .geometric_normal = {0.0, y, 0.0},
        .uv = {0.5 * (point.x + 1.0), 0.5 * (1.0 - y * point.z)},
        .tangent_u = {1.0, 0.0, 0.0},
        .tangent_v = {0.0, 0.0, -y},
    };
}

double Cylinder::local_reach(Vec3 direction) const
{
    // To the rim of a cap.
    return std::abs(direction.y) +
           std::sqrt(direction.x * direction.x + direction.z * direction.z);
}

std::optional<SurfacePoint> Cylinder::sample_local_surface(double u, double v) const
{
    const auto at = [&](Vec3 point, int part) {
        const LocalSurface surface = local_surface_at(point, part);
        return SurfacePoint{.point = point, .normal = surface.geometric_normal, .uv = surface.uv};
    };

    // The wall has an area of 4 pi and each cap one of pi. So the wall gets the first
    // two thirds of u, where u goes around it as a texture does, and each cap a sixth.
    if (u < 2.0 / 3.0) {
        const double angle = 2.0 * std::numbers::pi * (1.5 * u - 0.5);
        return at({std::sin(angle), 2.0 * v - 1.0, std::cos(angle)}, 0);
    }
    const int cap = u < 5.0 / 6.0 ? 1 : -1;
    const Vec2 disk = unit_square_to_unit_disk(6.0 * u - (cap == 1 ? 4.0 : 5.0), v);
    return at({disk.x, static_cast<double>(cap), disk.y}, cap);
}

double Cylinder::local_area() const
{
    return 6.0 * std::numbers::pi;
}

}  // namespace lt
