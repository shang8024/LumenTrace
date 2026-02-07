// The renderer for web pages:
//
//     import createEngine from './lumentrace.js';
//     const engine = await createEngine();
//     engine.writeFile('textures/earth.png', bytes);  // A file that scenes can name.
//     const problem = engine.check(sceneText);        // '' if there is none.
//     const pixels = engine.render(sceneText, {width: 480, height: 320});
//
// The pixels are a Float32Array: linear red, green and blue from the top left, row by row.
// The options are integrator, width, height, pixel_samples, light_samples and max_depth,
// which mean what they do on the command line, and pass (see RenderOptions). An engine has
// one thread. A page that wants to use several starts an engine in each of several workers
// and has them render different passes.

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

// Emscripten keeps files in memory. The scene and what it names are in this folder.
const std::filesystem::path folder = "/scene";
const std::filesystem::path scene_path = folder / "scene.json";

// The scene in use, so that only the first of its passes has to read it.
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

// What an error says, without the name of the scene file, which the page does not know.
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

// Read an option into a field, if the page gives it.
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

        // Sobol samples give paths the least noise. The other integrators can do with one
        // sample, which jittered ones have at the centre of the pixel.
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

        // The array is a copy, so it stays when the memory of pixels is used again.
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
