#pragma once

#include "camera.h"
#include "object.h"

#include <vector>

std::vector<unsigned char> render(int size, const Camera& camera, const Object3D& object);
