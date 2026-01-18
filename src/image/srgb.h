#pragma once

namespace lt {

// The sRGB curve. A file's bytes hold values on it, because equal steps along
// it look about equally far apart, and equal steps in the amount of light do
// not. Both functions map [0, 1] to [0, 1], and each undoes the other.
double linear_to_srgb(double linear);
double srgb_to_linear(double encoded);

}  // namespace lt
