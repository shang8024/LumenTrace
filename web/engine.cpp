// In JS, createEngine() resolves to an engine with writeFile(), check() and render().
// render() returns packed linear RGB (Float32Array, top row first). Use one worker per engine.

#include "io/files.h"
#include "io/scene_file.h"
#include "render/integrator.h"
#include "render/renderer.h"

#include <emscripten/bind.h>
#include <emscripten/val.h>

#include <cstddef>
#include <exception>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace {

using emscripten::val;

// Emscripten uses an in-memory filesystem for scenes and textures.
const std::filesystem::path folder = "/scene";
const std::filesystem::path scene_path = folder / "scene.json";

// Cache the parsed scene across passes.
std::string scene_text;
std::optional<lt::Scene> scene;

void write_file(const std::string& name, const std::string& bytes)
{
    const std::filesystem::path path = folder / name;
    std::filesystem::create_directories(path.parent_path());
    lt::write_file(path, bytes);
    scene.reset();
}

const lt::Scene& load(const std::string& text)
{
    if (!scene || text != scene_text) {
        scene.reset();
        std::filesystem::create_directories(folder);
        lt::write_file(scene_path, text);
        scene = lt::load_scene(scene_path);
        scene->build_bvh();
        scene_text = text;
    }
    return *scene;
}

std::string plain_message(const std::exception& error)
{
    const std::string message = error.what();
    const std::string file = scene_path.string() + ": ";
    return message.starts_with(file) ? message.substr(file.size()) : message;
}

std::string check(const std::string& text)
{
    try {
        load(text);
        return {};
    } catch (const std::exception& error) {
        return plain_message(error);
    }
}

template <typename Field>
void read(const val& options, const char* name, Field& field)
{
    if (const val option = options[name]; !option.isUndefined()) {
        field = option.as<Field>();
    }
}

val render(const std::string& text, const val& options)
{
    try {
        std::string integrator = "whitted";
        read(options, "integrator", integrator);

        lt::RenderOptions render_options;
        render_options.pattern =
            integrator == "path" ? lt::SamplePattern::sobol : lt::SamplePattern::jittered;
        read(options, "width", render_options.width);
        read(options, "height", render_options.height);
        read(options, "pixel_samples", render_options.samples_per_pixel);
        read(options, "pass", render_options.pass);

        lt::IntegratorOptions integrator_options;
        read(options, "max_depth", integrator_options.max_depth);
        read(options, "light_samples", integrator_options.light_samples);

        const lt::Image image = lt::render(
            load(text), *lt::make_integrator(integrator, integrator_options), render_options);

        std::vector<float> pixels;
        pixels.reserve(static_cast<std::size_t>(image.width()) *
                       static_cast<std::size_t>(image.height()) * 3);
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                const lt::Color& color = image.at(x, y);
                for (const double channel : {color.r, color.g, color.b}) {
                    pixels.push_back(static_cast<float>(channel));
                }
            }
        }

        // Copy the pixels so the array outlives the C++ image buffer.
        return val::global("Float32Array")
            .new_(emscripten::typed_memory_view(pixels.size(), pixels.data()));
    } catch (const std::exception& error) {
        val::global("Error").new_(plain_message(error)).throw_();
    }
    return val::undefined();
}

}  // namespace

EMSCRIPTEN_BINDINGS(lumentrace)
{
    emscripten::function("writeFile", &write_file);
    emscripten::function("check", &check);
    emscripten::function("render", &render);
}
