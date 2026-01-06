#pragma once

#include <cmath>

struct Vec3 {
    double x;
    double y;
    double z;
};

struct Ray {
    Vec3 origin;
    Vec3 direction;
};

inline Vec3 operator+(Vec3 lhs, Vec3 rhs)
{
    return {lhs.x + rhs.x, lhs.y + rhs.y, lhs.z + rhs.z};
}

inline Vec3 operator-(Vec3 lhs, Vec3 rhs)
{
    return {lhs.x - rhs.x, lhs.y - rhs.y, lhs.z - rhs.z};
}

inline Vec3 operator*(Vec3 v, double scale)
{
    return {v.x * scale, v.y * scale, v.z * scale};
}

inline double dot(Vec3 lhs, Vec3 rhs)
{
    return lhs.x * rhs.x + lhs.y * rhs.y + lhs.z * rhs.z;
}

inline Vec3 cross(Vec3 lhs, Vec3 rhs)
{
    return {
        lhs.y * rhs.z - lhs.z * rhs.y,
        lhs.z * rhs.x - lhs.x * rhs.z,
        lhs.x * rhs.y - lhs.y * rhs.x,
    };
}

inline Vec3 normalized(Vec3 v)
{
    return v * (1.0 / std::sqrt(dot(v, v)));
}

class AffineTransform {
public:
    // Axes are the world-space images of the three local unit axes.
    AffineTransform(Vec3 x_axis, Vec3 y_axis, Vec3 z_axis, Vec3 translation);

    Ray to_local(const Ray& ray) const;

private:
    Vec3 inverse_linear(Vec3 value) const;

    Vec3 translation_;
    Vec3 inverse_x_;
    Vec3 inverse_y_;
    Vec3 inverse_z_;
};
