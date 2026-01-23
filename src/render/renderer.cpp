#include "render/renderer.h"

#include "render/parallel.h"
#include "sampling/disc.h"
#include "sampling/rng.h"

#include <algorithm>
#include <stdexcept>

namespace lt {
namespace {

// The threads render the image in square tiles with this many pixels on a side.
constexpr int tile_side = 16;

}  // namespace

Image render(const Scene& scene, const Integrator& integrator, const RenderSettings& settings)
{
    Image image(settings.width, settings.height);

    const int side = samples_per_side(settings.samples_per_pixel);
    if (side == 0) {
        throw std::invalid_argument("The number of samples in a pixel must be a square");
    }
    if (settings.threads < 1) {
        throw std::invalid_argument("The number of threads must be at least 1");
    }

    // The image plane spans [-1, 1] on both axes whatever the resolution.
    const double aspect = static_cast<double>(settings.width) / settings.height;
    const double pixel_width = 2.0 / settings.width;
    const double pixel_height = 2.0 / settings.height;

    const auto render_pixel = [&](int x, int y) {
        // Each pixel has its own random numbers, so it does not matter which is
        // rendered first.
        const std::int64_t pixel = std::int64_t{y} * settings.width + x;
        Sampler sampler(settings.pattern, mix_bits(mix_bits(settings.seed + 1) +
                                                   static_cast<std::uint64_t>(pixel)));

        // Image y grows upward while rows grow downward.
        Color total;
        const auto add_sample = [&](double across, double down, DiscPoint lens_point) {
            const double sample_x = x + across;
            const double sample_y = y + down;
            const Ray ray =
                scene.camera.ray_at(-1.0 + sample_x * pixel_width, 1.0 - sample_y * pixel_height,
                                    aspect, lens_point);
            total += integrator.radiance(scene, ray, sampler);
        };
        if (scene.camera.has_lens()) {
            sampler.sample_squares(side, [&](double across, double down, double u, double v) {
                add_sample(across, down, square_to_disc(u, v));
            });
        } else {
            sampler.sample_square(
                side, [&](double across, double down) { add_sample(across, down, {}); });
        }
        image.at(x, y) = total * (1.0 / settings.samples_per_pixel);
    };

    // Start at the top left.
    const int columns = (settings.width + tile_side - 1) / tile_side;
    const int rows = (settings.height + tile_side - 1) / tile_side;
    parallel_for(columns * rows, settings.threads, [&](int tile) {
        const int left = tile % columns * tile_side;
        const int top = tile / columns * tile_side;
        const int right = std::min(left + tile_side, settings.width);
        const int bottom = std::min(top + tile_side, settings.height);
        for (int y = top; y < bottom; ++y) {
            for (int x = left; x < right; ++x) {
                render_pixel(x, y);
            }
        }
    });

    return image;
}

}  // namespace lt
