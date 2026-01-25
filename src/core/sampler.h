#pragma once

#include "core/vec.h"

#include <cstddef>
#include <cstdint>
#include <numeric>
#include <span>
#include <string_view>
#include <vector>

namespace lt {

// PCG32 (XSH RR, pcg-random.org). Unlike the standard library's distributions, it gives
// the same numbers on every compiler.
class Rng {
public:
    explicit Rng(std::uint64_t seed, std::uint64_t stream = 0);

    std::uint32_t next();  // Any 32-bit number, all equally likely.
    double uniform();      // In [0, 1).

private:
    std::uint64_t state_ = 0;
    std::uint64_t increment_;
};

// Scramble a number so that close numbers end up far apart, as SplitMix64
// does. Two numbers never give the same result. Use it to make seeds.
std::uint64_t mix_bits(std::uint64_t bits);

// Where the samples of a square are, such as those of a pixel.
enum class SamplePattern {
    grid,      // One at the centre of each cell of a grid.
    jittered,  // One at a random place in each cell of a grid. A single one is at the centre.
    random,    // Each at a random place in the square.
};

// The names parse_sample_pattern accepts, in the order of the patterns.
std::span<const std::string_view> sample_pattern_names();

// Throws std::invalid_argument for a name that is not in sample_pattern_names().
SamplePattern parse_sample_pattern(std::string_view name);

// How many samples lie along a side of a square grid of so many samples: 4 for 16.
// It is 0 if their number is not a square.
int grid_side(int samples);

// The point of the unit disk for the point (x, y) of the unit square. It is found in
// polar coordinates, as radius * (cos angle, sin angle). Shirley and Chiu's concentric
// map chooses the radius and the angle so that evenly spread points stay evenly spread.
Vec2 unit_square_to_unit_disk(double x, double y);

// The direction, of unit length, in the hemisphere around +z for the point (x, y) of the
// unit square: x is how high it is above the plane z = 0, and y is how far around the z
// axis. Evenly spread points give evenly spread directions.
Vec3 unit_square_to_hemisphere(double x, double y);

// The same, but with more directions near +z: as many as the cosine of the angle to +z is
// large. The point of the disk for (x, y) is lifted straight up to the hemisphere, so the
// middle of the square is +z and its edge is the horizon.
Vec3 unit_square_to_cosine_hemisphere(double x, double y);

// The same again, with as many directions as the cosine of the angle to +z, raised to a
// power, is large. They form a lobe around +z, the narrower the higher the exponent,
// which must not be negative. x and y are what they are in unit_square_to_hemisphere,
// and an exponent of 0 gives the same directions as it does.
Vec3 unit_square_to_lobe(double x, double y, double exponent);

// Chooses where samples are.
class Sampler {
public:
    Sampler(SamplePattern pattern, std::uint64_t seed) : pattern_(pattern), rng_(seed) {}

    // A number from 0 to 1, but not 1, that chance alone decides: the pattern has no say.
    // For what cannot be laid out ahead, such as the bounces of a path.
    double uniform() { return rng_.uniform(); }

    // Call visit(x, y) for each of side * side points of the unit square.
    template <typename Visit>
    void sample_unit_square(int side, Visit visit)
    {
        for (int row = 0; row < side; ++row) {
            for (int column = 0; column < side; ++column) {
                const double x = place(column, side);
                const double y = place(row, side);
                visit(x, y);
            }
        }
    }

    // The same for two unit squares at once, such as a pixel and a lens:
    // visit(x, y, u, v). Except in a grid, chance decides which points go together.
    template <typename Visit>
    void sample_two_unit_squares(int side, Visit visit)
    {
        // The cell of the second square that goes with each cell of the first.
        std::vector<int> cells(static_cast<std::size_t>(side * side));
        std::iota(cells.begin(), cells.end(), 0);
        if (pattern_ == SamplePattern::jittered) {
            shuffle(cells);
        }

        auto cell = cells.begin();
        sample_unit_square(side, [&](double x, double y) {
            const double u = place(*cell % side, side);
            const double v = place(*cell / side, side);
            ++cell;
            visit(x, y, u, v);
        });
    }

private:
    // One coordinate of a sample, which is in a given cell if there are cells.
    double place(int cell, int side)
    {
        if (pattern_ == SamplePattern::random) {
            return rng_.uniform();
        }
        const bool centered = pattern_ == SamplePattern::grid || side == 1;
        return (cell + (centered ? 0.5 : rng_.uniform())) / side;
    }

    // Put numbers in a random order, each order equally likely.
    void shuffle(std::vector<int>& numbers);

    SamplePattern pattern_;
    Rng rng_;
};

}  // namespace lt
