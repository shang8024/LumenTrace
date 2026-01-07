#pragma once

#include <cmath>

namespace lt {

// Linear RGB light or reflectance. Values are not clamped until an image is
// written out.
struct Color {
    double r = 0.0;
    double g = 0.0;
    double b = 0.0;
};

constexpr Color operator+(Color a, Color b)
{
    return {a.r + b.r, a.g + b.g, a.b + b.b};
}

constexpr Color& operator+=(Color& a, Color b)
{
    a = a + b;
    return a;
}

// Light filtered by a surface: each channel is scaled on its own.
constexpr Color operator*(Color a, Color b)
{
    return {a.r * b.r, a.g * b.g, a.b * b.b};
}

constexpr Color operator*(Color color, double scale)
{
    return {color.r * scale, color.g * scale, color.b * scale};
}

constexpr Color operator*(double scale, Color color)
{
    return color * scale;
}

inline bool is_finite(Color color)
{
    return std::isfinite(color.r) && std::isfinite(color.g) && std::isfinite(color.b);
}

}  // namespace lt
