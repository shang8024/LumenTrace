#include "image/srgb.h"

#include <cmath>

namespace lt {

// The numbers are those of the standard, IEC 61966-2-1. A straight piece near
// black keeps the slope finite there.

double linear_to_srgb(double linear)
{
    if (linear <= 0.0031308) {
        return 12.92 * linear;
    }
    return 1.055 * std::pow(linear, 1.0 / 2.4) - 0.055;
}

double srgb_to_linear(double encoded)
{
    if (encoded <= 0.04045) {
        return encoded / 12.92;
    }
    return std::pow((encoded + 0.055) / 1.055, 2.4);
}

}  // namespace lt
