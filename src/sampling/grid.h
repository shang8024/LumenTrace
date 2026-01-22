#pragma once

#include "sampling/rng.h"

#include <cmath>

namespace lt {

// How many cells there are along each side of a square grid of so many samples,
// one to a cell. 0 if their number is not a square.
inline int samples_per_side(int samples)
{
    if (samples < 1) {
        return 0;
    }
    const int side = static_cast<int>(std::lround(std::sqrt(samples)));
    return side * side == samples ? side : 0;
}

// Cut the square from 0 to 1 into a grid with so many cells along each side, and
// call visit(x, y) with a random point of each. If there is one cell, the point
// is its centre, and no random numbers are used.
template <typename Visit>
void sample_grid(int side, Rng& rng, Visit visit)
{
    const auto place_in_cell = [&] { return side == 1 ? 0.5 : rng.uniform(); };
    for (int row = 0; row < side; ++row) {
        for (int column = 0; column < side; ++column) {
            const double x = (column + place_in_cell()) / side;
            const double y = (row + place_in_cell()) / side;
            visit(x, y);
        }
    }
}

}  // namespace lt
