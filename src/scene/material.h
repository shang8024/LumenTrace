#pragma once

#include "math/color.h"
#include "math/uv.h"
#include "scene/texture.h"

#include <algorithm>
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

    // Light that the front of the surface gives off. It lights nothing else in the
    // scene.
    Color emission{0.0, 0.0, 0.0};

    // Filters the colours above, if there is one.
    std::shared_ptr<const Texture> texture{};

    // How much of the surface there is at each place, if it has holes: the red of this
    // picture, from 0 for a hole to 1 for a place that hides all that is behind it.
    std::shared_ptr<const Texture> alpha_map{};

    // Where the surface seems to face at each place, if it is to look rough. Red, green
    // and blue from 0 to 1 stand for -1 to 1 to where u grows, to where v grows and out
    // of the surface. So (0.5, 0.5, 1) is straight out.
    std::shared_ptr<const Texture> normal_map{};

    Color color_at(Uv uv) const { return texture ? color * texture->at(uv) : color; }
    Color emission_at(Uv uv) const { return texture ? emission * texture->at(uv) : emission; }
    double alpha_at(Uv uv) const
    {
        return alpha_map ? std::clamp(alpha_map->at(uv).r, 0.0, 1.0) : 1.0;
    }
};

}  // namespace lt
