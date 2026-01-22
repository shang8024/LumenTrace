#pragma once

#include "image/image.h"
#include "render/integrator.h"
#include "scene/scene.h"

#include <cstdint>

namespace lt {

struct RenderSettings {
    int width = 512;
    int height = 512;

    // A square number. Each pixel is split into that many cells, and a ray goes
    // through a random point of each. With 1, it goes through the centre.
    int samples_per_pixel = 1;

    std::uint64_t seed = 0;  // Another seed gives other random numbers.

    int threads = 1;  // How many to render on. The image is the same with any number.
};

// Draw what the scene's camera sees. A pixel is the average of its samples. The
// same settings always give the same image.
Image render(const Scene& scene, const Integrator& integrator, const RenderSettings& settings);

}  // namespace lt
