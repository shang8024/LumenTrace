#pragma once

#include "image/image.h"
#include "render/integrator.h"
#include "sampling/sampler.h"
#include "scene/scene.h"

#include <cstdint>

namespace lt {

struct RenderSettings {
    int width = 512;
    int height = 512;

    // How many rays go through each pixel, a square number, and where they and all
    // other samples are.
    int samples_per_pixel = 1;
    SamplePattern pattern = SamplePattern::jittered;
    std::uint64_t seed = 0;  // Another seed gives other random numbers.

    int threads = 1;  // How many to render on. The image is the same with any number.
};

// Draw what the scene's camera sees. A pixel is the average of its samples. The
// same settings always give the same image.
Image render(const Scene& scene, const Integrator& integrator, const RenderSettings& settings);

}  // namespace lt
