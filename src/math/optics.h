#pragma once

#include "math/vec3.h"

#include <cmath>
#include <optional>

namespace lt {

// Both functions are about light that meets the surface between two clear
// materials, such as air and glass. The ratio is the refractive index on the side
// the light comes from, divided by the index on the other side.

// Where light goes on to past the surface, by Snell's law. Empty when none gets
// past. The direction and the normal have unit length, and the normal points to
// the side the light comes from.
inline std::optional<Vec3> refract(Vec3 direction, Vec3 normal, double ratio)
{
    const double cos_in = -dot(direction, normal);
    const double sin2_out = ratio * ratio * (1.0 - cos_in * cos_in);
    if (sin2_out > 1.0) {
        return std::nullopt;
    }
    return direction * ratio + normal * (ratio * cos_in - std::sqrt(1.0 - sin2_out));
}

// The share of the light that the surface reflects, by Fresnel's equations for
// light that is not polarised. cos_in is the cosine of the angle between the
// light and the normal, from 0 to 1.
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

}  // namespace lt
