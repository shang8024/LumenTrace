#pragma once

#include <cassert>
#include <cmath>

namespace lt {

struct Vec3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

constexpr Vec3 operator+(Vec3 a, Vec3 b)
{
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

constexpr Vec3 operator-(Vec3 a, Vec3 b)
{
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

constexpr Vec3 operator-(Vec3 v)
{
    return {-v.x, -v.y, -v.z};
}

constexpr Vec3 operator*(Vec3 v, double scale)
{
    return {v.x * scale, v.y * scale, v.z * scale};
}

constexpr Vec3 operator*(double scale, Vec3 v)
{
    return v * scale;
}

constexpr double dot(Vec3 a, Vec3 b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

// Right-handed: cross(x, y) is z.
constexpr Vec3 cross(Vec3 a, Vec3 b)
{
    return {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x,
    };
}

inline double length(Vec3 v)
{
    return std::sqrt(dot(v, v));
}

inline bool is_finite(Vec3 v)
{
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

// The vector must have a finite, non-zero length. Check input that may be
// degenerate before calling this.
inline Vec3 normalized(Vec3 v)
{
    const double v_length = length(v);
    assert(v_length > 0.0 && std::isfinite(v_length));
    return v * (1.0 / v_length);
}

// Where a direction goes after bouncing off a mirror. The normal has unit
// length and may point to either side of the mirror.
constexpr Vec3 reflect(Vec3 direction, Vec3 normal)
{
    return direction - normal * (2.0 * dot(direction, normal));
}

// Turn a direction to the side of a surface that the normal points to, so that it
// goes just above the surface. One on that side already is kept. Both have unit length.
inline Vec3 turned_to_side(Vec3 direction, Vec3 normal)
{
    const double height = dot(direction, normal);
    return height > 0.0 ? direction : normalized(direction + normal * (0.001 - height));
}

}  // namespace lt
