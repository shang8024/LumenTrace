#include "render.h"

#include <charconv>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string_view>

namespace {

constexpr std::string_view usage =
    "Usage: lumentrace size output_name [--scene sphere|ambient]\n"
    "           size = Image size (both along x and y)\n"
    "           output_name = Name of the output file, e.g. MyRender.ppm\n"
    "           --scene = Built-in scene sphere (default) or ambient\n"
    "       lumentrace --help\n";

constexpr int max_image_size = 4096;

}  // namespace

int main(int argc, char* argv[])
{
    if (argc == 1 || (argc == 2 && std::string_view{argv[1]} == "--help")) {
        std::cout << usage;
        return EXIT_SUCCESS;
    }

    if (argc != 3 && argc != 5) {
        std::cerr << "lumentrace: invalid arguments\n" << usage;
        return EXIT_FAILURE;
    }

    const std::string_view scene_name = argc == 5 ? argv[4] : "sphere";
    if ((argc == 5 && std::string_view{argv[3]} != "--scene") ||
        (scene_name != "sphere" && scene_name != "ambient")) {
        std::cerr << "lumentrace: expected --scene sphere or --scene ambient\n";
        return EXIT_FAILURE;
    }
    const ScenePreset preset = scene_name == "ambient" ? ScenePreset::ambient : ScenePreset::sphere;

    const std::string_view size_arg{argv[1]};
    const char* const size_end = size_arg.data() + size_arg.size();
    int size = 0;
    const auto [end, error] = std::from_chars(size_arg.data(), size_end, size);
    if (error != std::errc{} || end != size_end || size < 1 || size > max_image_size) {
        std::cerr << "lumentrace: size must be an integer from 1 to "
                  << max_image_size << '\n';
        return EXIT_FAILURE;
    }

    // Open the destination before tracing the image.
    const char* const output_name = argv[2];
    std::ofstream output(output_name, std::ios::binary);
    if (!output) {
        std::cerr << "lumentrace: could not open output file for writing: " << output_name << '\n';
        return EXIT_FAILURE;
    }

    std::cerr << "Rendering image at " << size << " x " << size << '\n'
              << "Output file name: " << output_name << '\n';

    // Set up a camera at the origin, looking along the positive Z axis.
    constexpr Vec3 camera_position{0.0, 0.0, 0.0};
    constexpr Vec3 camera_forward{0.0, 0.0, 1.0};
    constexpr Vec3 camera_up{0.0, 1.0, 0.0};
    const double vertical_fov_degrees = preset == ScenePreset::ambient ? 66.0 : 90.0;
    const Camera camera(camera_position, camera_forward, camera_up, vertical_fov_degrees);

    const Scene scene = make_scene(preset);
    const auto pixels = render(size, camera, scene);

    // Write the PPM header, followed by the pixels in row order.
    output << "P6\n" << size << ' ' << size << "\n255\n";
    output.write(reinterpret_cast<const char*>(pixels.data()),
                 static_cast<std::streamsize>(pixels.size()));
    output.close();

    if (!output) {
        std::cerr << "lumentrace: could not write " << output_name << '\n';
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
