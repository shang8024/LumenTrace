#pragma once

#include "image/image.h"
#include "render/integrator.h"
#include "scene/scene.h"

namespace lt {

struct RenderSettings {
    int width = 512;
    int height = 512;
};

// Trace one ray through the centre of each pixel of the scene's camera.
Image render(const Scene& scene, const Integrator& integrator, const RenderSettings& settings);

}  // namespace lt
