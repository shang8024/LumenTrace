#pragma once

#include <cassert>
#include <cmath>
#include <limits>

namespace lt {

inline constexpr double infinity = std::numeric_limits<double>::infinity();

// A point of a plane, such as a place in a texture or on a lens.
struct Vec2 {
    double x = 0.0;
    double y = 0.0;
};

// Three numbers: x, y, z for a point or a direction, and r, g, b for a colour. As in GLSL
// and GLM, r is another name for x, g for y and b for z.
struct Vec3 {
    constexpr Vec3() : Vec3(0.0, 0.0, 0.0) {}
    constexpr Vec3(double first, double second, double third) : x(first), y(second), z(third) {}

    union { double x; double r; };
    union { double y; double g; };
    union { double z; double b; };
};

// Linear RGB light or reflectance. Values are clamped only when an image is written.
using Color = Vec3;

constexpr Vec3 operator+(Vec3 a, Vec3 b)
{
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

constexpr Vec3& operator+=(Vec3& a, Vec3 b)
{
    a = a + b;
    return a;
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

// Each component on its own, as when a surface filters light.
constexpr Vec3 operator*(Vec3 a, Vec3 b)
{
    return {a.x * b.x, a.y * b.y, a.z * b.z};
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

// The length must be finite and not zero.
inline Vec3 normalized(Vec3 v)
{
    const double v_length = length(v);
    assert(v_length > 0.0 && std::isfinite(v_length));
    return v * (1.0 / v_length);
}

// Turns a vector the way that takes +z to an axis of unit length. So a direction that is
// given around +z, such as a sample of a hemisphere, comes to lie around a surface normal
// in the same way. How far the turn goes around the axis itself is not said. Without a
// branch, as in "Building an Orthonormal Basis, Revisited" by Duff and others (2017).
inline Vec3 rotate_z_to(Vec3 axis, Vec3 v)
{
    const double sign = std::copysign(1.0, axis.z);
    const double a = -1.0 / (sign + axis.z);
    const double b = axis.x * axis.y * a;
    const Vec3 x_axis{1.0 + sign * axis.x * axis.x * a, sign * b, -sign * axis.x};
    const Vec3 y_axis{b, sign + axis.y * axis.y * a, -axis.y};
    return x_axis * v.x + y_axis * v.y + axis * v.z;
}

}  // namespace lt
