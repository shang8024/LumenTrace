#include "render.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

namespace {

unsigned char rgb_byte(double value)
{
    return static_cast<unsigned char>(std::lround(255.0 * std::clamp(value, 0.0, 1.0)));
}

}  // namespace

std::vector<unsigned char> render(int size, const Camera& camera, const Scene& scene)
{
    // Reserve space for the image, three RGB bytes per pixel.
    std::vector<unsigned char> pixels;
    pixels.reserve(static_cast<std::size_t>(size) * size * 3);

    const double pixel_width = 2.0 / size;
    const double far_limit = std::numeric_limits<double>::infinity();
    const Rgb ambient_light = scene.ambient_light;

    // Trace one ray through the center of each pixel, starting at the top left.
    for (int y = 0; y < size; ++y) {
        const double image_y = 1.0 - (y + 0.5) * pixel_width;
        for (int x = 0; x < size; ++x) {
            const double image_x = -1.0 + (x + 0.5) * pixel_width;
            const Ray ray = camera.ray_at(image_x, image_y);

            // Apply ambient light to the nearest surface. Misses stay black.
            Rgb color{};
            if (const auto hit = scene.closest_hit(ray, 0.0, far_limit)) {
                const Material& material = hit->object->material();
                color = {
                    material.ambient * material.color.r * ambient_light.r,
                    material.ambient * material.color.g * ambient_light.g,
                    material.ambient * material.color.b * ambient_light.b,
                };
            }

            pixels.insert(pixels.end(), {rgb_byte(color.r), rgb_byte(color.g), rgb_byte(color.b)});
        }
    }

    return pixels;
}
