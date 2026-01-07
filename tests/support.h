#pragma once

#include "check.h"

#include "math/vec3.h"

#include <cmath>

namespace test {

inline bool nearly_equal(lt::Vec3 a, lt::Vec3 b, double tolerance)
{
    return std::abs(a.x - b.x) <= tolerance && std::abs(a.y - b.y) <= tolerance &&
           std::abs(a.z - b.z) <= tolerance;
}

}  // namespace test
