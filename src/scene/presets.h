#pragma once

#include "scene/scene.h"

#include <span>
#include <string_view>

namespace lt {

// The names make_scene accepts.
std::span<const std::string_view> scene_names();

// Build one of the built-in scenes. Throws std::invalid_argument for a name
// that is not in scene_names().
Scene make_scene(std::string_view name);

}  // namespace lt
