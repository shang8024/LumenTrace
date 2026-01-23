#pragma once

#include "sampling/rng.h"

#include <cstdint>
#include <span>
#include <string_view>

namespace lt {

// Where the samples of a square are, such as those of a pixel.
enum class SamplePattern {
    regular,   // One at the centre of each cell of a grid.
    jittered,  // One at a random place in each cell of a grid. A single one is at the centre.
    random,    // Each at a random place in the square.
};

// The names sample_pattern accepts.
std::span<const std::string_view> sample_pattern_names();

// Throws std::invalid_argument for a name that is not in sample_pattern_names().
SamplePattern sample_pattern(std::string_view name);

// How many samples there are along each side of a square grid of so many. 0 if
// their number is not a square.
int samples_per_side(int samples);

// Chooses where samples are.
class Sampler {
public:
    // Another seed gives other random places.
    Sampler(SamplePattern pattern, std::uint64_t seed) : pattern_(pattern), rng_(seed) {}

    // Call visit(x, y) with the place of each sample in the square from 0 to 1. There
    // are side * side of them.
    template <typename Visit>
    void sample_square(int side, Visit visit)
    {
        for (int row = 0; row < side; ++row) {
            for (int column = 0; column < side; ++column) {
                const double x = place(column, side);
                const double y = place(row, side);
                visit(x, y);
            }
        }
    }

    // The same for two squares at once, such as a pixel and a lens: call
    // visit(x, y, u, v) with a place in each. The places in each square are as
    // above. Unless they are regular, it is left to chance which go together.
    template <typename Visit>
    void sample_squares(int side, Visit visit)
    {
        // The cell of the second square that goes with the first cell of the first.
        // The others follow in order.
        const int cells = side * side;
        const bool by_chance = pattern_ == SamplePattern::jittered;
        int cell = by_chance ? static_cast<int>(rng_.uniform() * cells) : 0;
        sample_square(side, [&](double x, double y) {
            const double u = place(cell % side, side);
            const double v = place(cell / side, side);
            visit(x, y, u, v);
            cell = (cell + 1) % cells;
        });
    }

private:
    // One coordinate of a sample, which is in a given cell if there are cells.
    double place(int cell, int side)
    {
        if (pattern_ == SamplePattern::random) {
            return rng_.uniform();
        }
        const bool centred = pattern_ == SamplePattern::regular || side == 1;
        return (cell + (centred ? 0.5 : rng_.uniform())) / side;
    }

    SamplePattern pattern_;
    Rng rng_;
};

}  // namespace lt
