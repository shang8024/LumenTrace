#include "render/renderer.h"

#include "sampling/grid.h"
#include "sampling/rng.h"

#include <stdexcept>

namespace lt {

Image render(const Scene& scene, const Integrator& integrator, const RenderSettings& settings)
{
    Image image(settings.width, settings.height);

    const int side = samples_per_side(settings.samples_per_pixel);
    if (side == 0) {
        throw std::invalid_argument("The number of samples in a pixel must be a square");
    }

    // The image plane spans [-1, 1] on both axes whatever the resolution.
    const double aspect = static_cast<double>(settings.width) / settings.height;
    const double pixel_width = 2.0 / settings.width;
    const double pixel_height = 2.0 / settings.height;

    // Start at the top left. Image y grows upward while rows grow downward.
    std::uint64_t pixel = 0;
    for (int y = 0; y < settings.height; ++y) {
        for (int x = 0; x < settings.width; ++x) {
            // Each pixel has its own random numbers, so it does not matter
            // which is rendered first.
            Rng rng(mix_bits(mix_bits(settings.seed + 1) + pixel));
            ++pixel;

            Color total;
            sample_grid(side, rng, [&](double across, double down) {
                const double sample_x = x + across;
                const double sample_y = y + down;
                const Ray ray = scene.camera.ray_at(-1.0 + sample_x * pixel_width,
                                                    1.0 - sample_y * pixel_height, aspect);
                total += integrator.radiance(scene, ray, rng);
            });
            image.at(x, y) = total * (1.0 / settings.samples_per_pixel);
        }
    }

    return image;
}

}  // namespace lt
