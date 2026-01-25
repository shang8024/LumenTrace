#pragma once

#include "core/vec.h"

#include <cmath>
#include <optional>

namespace lt {

// The mirror image of a direction. The unit normal may point to either side.
constexpr Vec3 reflect(Vec3 direction, Vec3 normal)
{
    return direction - normal * (2.0 * dot(direction, normal));
}

// Turn a unit direction to the side that the unit normal points to, just above the
// surface. One on that side already is kept.
inline Vec3 clamp_to_hemisphere(Vec3 direction, Vec3 normal)
{
    const double height = dot(direction, normal);
    return height > 0.0 ? direction : normalized(direction + normal * (0.001 - height));
}

// Below, ratio is the refractive index on the side the light comes from, divided by the
// index on the other side.

// Where light goes past the surface, by Snell's law. Empty on total internal reflection.
// Both vectors have unit length, and the normal points to where the light comes from.
inline std::optional<Vec3> refract(Vec3 direction, Vec3 normal, double ratio)
{
    const double cos_in = -dot(direction, normal);
    const double sin2_out = ratio * ratio * (1.0 - cos_in * cos_in);
    if (sin2_out > 1.0) {
        return std::nullopt;
    }
    return direction * ratio + normal * (ratio * cos_in - std::sqrt(1.0 - sin2_out));
}

// The share of unpolarised light that the surface reflects, by Fresnel's equations.
// cos_in is the cosine of the angle between the light and the normal, from 0 to 1.
inline double fresnel_reflectance(double cos_in, double ratio)
{
    const double sin2_out = ratio * ratio * (1.0 - cos_in * cos_in);
    if (sin2_out >= 1.0) {
        return 1.0;
    }

    const double cos_out = std::sqrt(1.0 - sin2_out);
    const double across = (ratio * cos_in - cos_out) / (ratio * cos_in + cos_out);
    const double along = (cos_in - ratio * cos_out) / (cos_in + ratio * cos_out);
    return 0.5 * (across * across + along * along);
}

// The share of light that gets through some thickness of glass, by Beer's law. glass is
// what is left of white light after one unit of it.
inline Color beer_transmittance(Color glass, double thickness)
{
    return {std::pow(glass.r, thickness), std::pow(glass.g, thickness),
            std::pow(glass.b, thickness)};
}

}  // namespace lt
