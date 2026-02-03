#pragma once

#include "core/image.h"
#include "core/sampler.h"
#include "render/integrator.h"
#include "scene/scene.h"

#include <cstdint>

namespace lt {

struct RenderOptions {
    int width = 512;
    int height = 512;

    // How many rays go through each pixel, a square number, and where they and all
    // other samples are.
    int samples_per_pixel = 1;
    SamplePattern pattern = SamplePattern::jittered;
    std::uint64_t seed = 0;  // Another seed gives other random numbers.

    // For an image that is made bit by bit, as the average of several. Each is a pass, they
    // count from 0, and each has other samples. With SamplePattern::sobol the average of the
    // first few is the same as one image with as many samples as they have together.
    int pass = 0;

    int threads = 1;  // How many to render on. The image is the same with any number.
};

// Draw what the scene's camera sees. A pixel is the average of its samples. The
// same options always give the same image.
Image render(const Scene& scene, const Integrator& integrator, const RenderOptions& options);

}  // namespace lt
