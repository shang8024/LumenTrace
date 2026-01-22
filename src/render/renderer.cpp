#include "render/renderer.h"

#include "sampling/rng.h"

#include <cmath>
#include <stdexcept>

namespace lt {

int samples_per_side(int samples_per_pixel)
{
    if (samples_per_pixel < 1) {
        return 0;
    }
    const int side = static_cast<int>(std::lround(std::sqrt(samples_per_pixel)));
    return side * side == samples_per_pixel ? side : 0;
}

Image render(const Scene& scene, const Integrator& integrator, const RenderSettings& settings)
{
    Image image(settings.width, settings.height);

    const int cells = samples_per_side(settings.samples_per_pixel);
    if (cells == 0) {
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

            const auto place_in_cell = [&] { return cells == 1 ? 0.5 : rng.uniform(); };
            Color total;
            for (int row = 0; row < cells; ++row) {
                for (int column = 0; column < cells; ++column) {
                    const double sample_x = x + (column + place_in_cell()) / cells;
                    const double sample_y = y + (row + place_in_cell()) / cells;
                    const Ray ray = scene.camera.ray_at(-1.0 + sample_x * pixel_width,
                                                        1.0 - sample_y * pixel_height, aspect);
                    total += integrator.radiance(scene, ray, rng);
                }
            }
            image.at(x, y) = total * (1.0 / settings.samples_per_pixel);
        }
    }

    return image;
}

}  // namespace lt
