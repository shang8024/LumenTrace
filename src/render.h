#pragma once

#include "camera.h"
#include "scene.h"

#include <vector>

std::vector<unsigned char> render(int size, const Camera& camera, const Scene& scene);
