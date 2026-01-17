#pragma once

#include "math/color.h"

namespace lt {

// How a surface answers to light. Every share except ambient is off by default.
struct Material {
    Color color{1.0, 1.0, 1.0};
    double ambient = 1.0;     // Share of the scene's ambient light the surface returns.
    double diffuse = 0.0;     // Share of a lamp's light scattered evenly, in the surface colour.
    double specular = 0.0;    // Strength of the highlight, in the lamp's colour.
    double shininess = 32.0;  // A higher value gives a smaller highlight.

    // How much of a mirror the surface is, from 0 to 1. The shading above makes
    // up the rest of its colour.
    double reflectivity = 0.0;
};

}  // namespace lt
