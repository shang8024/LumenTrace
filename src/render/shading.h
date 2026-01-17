#pragma once

#include "math/color.h"
#include "math/vec3.h"
#include "scene/scene.h"

namespace lt {

// Light that reaches every surface equally.
Color ambient_lighting(const Scene& scene, const Material& material);

// Ambient light plus the light each lamp sends to the hit point and on to the
// viewer, by the Phong model. A lamp hidden by something in the scene adds
// nothing. to_viewer has unit length. A surface is lit on the side the viewer
// sees, so both sides of a flat shape can be shaded.
Color direct_lighting(const Scene& scene, const SceneHit& hit, Vec3 to_viewer);

}  // namespace lt
