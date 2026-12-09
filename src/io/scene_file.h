#pragma once

#include "scene/scene.h"

#include <filesystem>

namespace lt {

// Load a JSON scene. Parse errors report the file and field path.
Scene load_scene(const std::filesystem::path& path);

}  // namespace lt
