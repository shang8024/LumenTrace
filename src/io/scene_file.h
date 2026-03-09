#pragma once

#include "scene/scene.h"

#include <filesystem>

namespace lt {

// Load a scene from a JSON file. docs/scene-files.md describes the format.
// Throws std::runtime_error when the file cannot be used. The message names the
// file and the place in it, such as objects[1].transform[0].scale.
Scene load_scene(const std::filesystem::path& path);

}  // namespace lt
