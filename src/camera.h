#pragma once

#include "utils.h"

class Camera {
public:
    // Forward and up define the camera axes. The vertical field of view is in degrees.
    Camera(Vec3 position, Vec3 forward, Vec3 up, double vertical_fov_degrees);

    // Image-plane coordinates range from -1 to 1 on each axis.
    Ray ray_at(double x, double y) const;

private:
    Vec3 position_;
    Vec3 forward_;
    Vec3 image_right_;
    Vec3 image_up_;
};
