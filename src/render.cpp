#include "render.h"

#include <cstddef>
#include <limits>

std::vector<unsigned char> render(int size, const Camera& camera, const Object3D& object)
{
    // Reserve space for the image, three RGB bytes per pixel.
    std::vector<unsigned char> pixels;
    pixels.reserve(static_cast<std::size_t>(size) * size * 3);

    const double pixel_width = 2.0 / size;
    const double far_limit = std::numeric_limits<double>::infinity();

    // Trace one ray through the center of each pixel, starting at the top left.
    for (int y = 0; y < size; ++y) {
        const double image_y = 1.0 - (y + 0.5) * pixel_width;
        for (int x = 0; x < size; ++x) {
            const double image_x = -1.0 + (x + 0.5) * pixel_width;
            const Ray ray = camera.ray_at(image_x, image_y);
            const bool hit = object.intersect(ray, 0.0, far_limit).has_value();

            // Write all three channels for both hits and misses.
            const unsigned char value = hit ? 255 : 0;
            pixels.insert(pixels.end(), {value, value, value});
        }
    }

    return pixels;
}
