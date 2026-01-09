#pragma once

#include "math/color.h"

namespace lt {

struct Material {
    Color color{1.0, 1.0, 1.0};
    double ambient = 1.0;  // Share of the scene's ambient light the surface returns.
};

}  // namespace lt
