#include "render/renderer.h"

namespace lt {

Image render(const Scene& scene, const Integrator& integrator, const RenderSettings& settings)
{
    Image image(settings.width, settings.height);

    // The image plane spans [-1, 1] on both axes whatever the resolution.
    const double aspect = static_cast<double>(settings.width) / settings.height;
    const double pixel_width = 2.0 / settings.width;
    const double pixel_height = 2.0 / settings.height;

    // Start at the top left. Image y grows upward while rows grow downward.
    for (int y = 0; y < settings.height; ++y) {
        const double image_y = 1.0 - (y + 0.5) * pixel_height;
        for (int x = 0; x < settings.width; ++x) {
            const double image_x = -1.0 + (x + 0.5) * pixel_width;
            const Ray ray = scene.camera.ray_at(image_x, image_y, aspect);
            image.at(x, y) = integrator.radiance(scene, ray);
        }
    }

    return image;
}

}  // namespace lt
