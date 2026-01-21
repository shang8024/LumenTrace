#pragma once

#include "math/color.h"
#include "math/uv.h"
#include "scene/texture.h"

#include <memory>

namespace lt {

// How a surface answers to light. Every share except ambient is off by default.
struct Material {
    // Of the surface. Glass has it inside too: it is what is left of white light
    // that has gone one unit through the glass.
    Color color{1.0, 1.0, 1.0};

    double ambient = 1.0;     // Share of the scene's ambient light the surface returns.
    double diffuse = 0.0;     // Share of a lamp's light scattered evenly, in the surface colour.
    double specular = 0.0;    // Strength of the highlight, in the lamp's colour.
    double shininess = 32.0;  // A higher value gives a smaller highlight.

    // How much of a mirror the surface is and how much of it is glass. Neither
    // is below 0, and they add up to at most 1. The shading above makes up the
    // rest.
    double reflectivity = 0.0;
    double transparency = 0.0;

    double ior = 1.5;  // The glass's index of refraction, at least 1.

    // Filters the colour above, if there is one.
    std::shared_ptr<const Texture> texture{};

    Color color_at(Uv uv) const { return texture ? color * texture->at(uv) : color; }
};

}  // namespace lt
