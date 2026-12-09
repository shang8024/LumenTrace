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

    // Samples per pixel must be a positive square number.
    int samples_per_pixel = 1;
    SamplePattern pattern = SamplePattern::jittered;
    std::uint64_t seed = 0;

    // Zero-based sampling pass. Equal-sized Sobol passes use consecutive blocks.
    int pass = 0;

    int threads = 1;
};

Image render(const Scene& scene, const Integrator& integrator, const RenderOptions& options);

}  // namespace lt
