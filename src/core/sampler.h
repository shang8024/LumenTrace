#pragma once

#include "core/vec.h"

#include <algorithm>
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
    sobol,     // The points of a Sobol sequence, which are spread evenly however many there
               // are, in a random order and scrambled.
};

// The names parse_sample_pattern accepts, in the order of the patterns.
std::span<const std::string_view> sample_pattern_names();

// Throws std::invalid_argument for a name that is not in sample_pattern_names().
SamplePattern parse_sample_pattern(std::string_view name);

// The point with a given index in Sobol's sequence in two dimensions. Halve the sides of
// the unit square, each as often as you like, until there are 2^m cells: the first 2^m
// points lie one in each cell, and so do the next 2^m, and so on. The first coordinate
// alone is the index with its bits in reverse order, read as a binary fraction.
Vec2 sobol_point(std::uint32_t index);

// Owen scrambling of a number from 0 to 1, given as a 32-bit binary fraction: 0x80000000
// is 1/2. It swaps the two halves of the range or leaves them, then the two halves of
// each half, and so on down to the smallest steps. The seed decides which. Numbers that
// share a half, a quarter or any such part still share one afterward, so points that
// were spread evenly stay so, and yet each can end up anywhere. It is the hash of Laine
// and Karras between two bit reversals: Burley, "Practical Hash-based Owen Scrambling",
// Journal of Computer Graphics Techniques 9(4), 2020.
std::uint32_t owen_scramble(std::uint32_t fraction, std::uint32_t seed);

// The point with a given index in a Sobol sequence that a seed has changed. The points
// come in another order: the indices are scrambled as the coordinates are, so that each
// run of 2^m points that starts at a multiple of 2^m still has one in each cell. And
// each coordinate is scrambled. Another seed gives points that have nothing to do with
// these.
Vec2 scrambled_sobol_point(std::uint32_t index, std::uint64_t seed);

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
    // Samplers with the same seed and other passes choose other samples. Under
    // SamplePattern::sobol they take turns at one sequence: each goes on where the pass
    // before it ended, if they all take as many samples.
    Sampler(SamplePattern pattern, std::uint64_t seed, int pass = 0)
        : pattern_(pattern),
          rng_(seed ^ mix_bits(static_cast<std::uint64_t>(pass))),
          sobol_seed_(mix_bits(seed + 1)),
          sobol_index_(static_cast<std::uint32_t>(pass))
    {
    }

    // A number from 0 to 1, but not 1, for what cannot be laid out ahead, such as the
    // bounces of a path. Under most patterns chance alone decides it. Under
    // SamplePattern::sobol the samples of a square get the numbers of one sequence when
    // each asks at the same step of its work, so their numbers are spread evenly.
    double uniform()
    {
        return pattern_ == SamplePattern::sobol ? next_sobol_number() : rng_.uniform();
    }

    // The same for a point of the unit square.
    Vec2 unit_square_point()
    {
        if (pattern_ == SamplePattern::sobol) {
            return next_sobol_point();
        }
        const double x = rng_.uniform();
        const double y = rng_.uniform();
        return {x, y};
    }

    // Call visit(x, y) for each of side * side points of the unit square.
    template <typename Visit>
    void sample_unit_square(int side, Visit visit)
    {
        if (pattern_ == SamplePattern::sobol) {
            for_each_sobol_sample(side * side, [&] {
                const Vec2 point = next_sobol_point();
                visit(point.x, point.y);
            });
            return;
        }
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
        if (pattern_ == SamplePattern::sobol) {
            for_each_sobol_sample(side * side, [&] {
                const Vec2 first = next_sobol_point();
                const Vec2 second = next_sobol_point();
                visit(first.x, first.y, second.x, second.y);
            });
            return;
        }

        // The cell of the second square that goes with each cell of the first.
        std::vector<int> cells(static_cast<std::size_t>(side * side));
        std::iota(cells.begin(), cells.end(), 0);
        if (pattern_ == SamplePattern::jittered) {
            // Put them in a random order, each order equally likely: choose each from those
            // that are left.
            for (auto next = cells.begin(); next != cells.end(); ++next) {
                const double left = static_cast<double>(cells.end() - next);
                std::iter_swap(next, next + static_cast<std::ptrdiff_t>(rng_.uniform() * left));
            }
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

    // Under SamplePattern::sobol each sample has an index, and whatever it asks for comes
    // from a sequence of its own: the first thing from one sequence, the next from
    // another. A sample gets the point with its index in each. So what all the samples
    // ask for first is spread evenly, and so is what they ask for next. A number is the
    // first coordinate of a point.
    double next_sobol_number();
    Vec2 next_sobol_point();

    // Calls visit() for each of count samples in turn. What it takes from this sampler
    // meanwhile belongs to that sample.
    template <typename Visit>
    void for_each_sobol_sample(int count, Visit visit)
    {
        // A sample can have samples of its own, such as a ray through a pixel that looks
        // at many points of a lamp. Each such sample of the square outside takes the next
        // count points, so that all of them together are spread evenly too.
        const auto points = static_cast<std::uint32_t>(count);
        const std::uint32_t outside = sobol_index_;
        const std::uint32_t first = sobol_sequence_;
        std::uint32_t last = first;
        for (std::uint32_t i = 0; i < points; ++i) {
            sobol_index_ = outside * points + i;
            sobol_sequence_ = first;
            visit();
            last = std::max(last, sobol_sequence_);
        }
        sobol_index_ = outside;
        sobol_sequence_ = last;
    }

    SamplePattern pattern_;
    Rng rng_;
    std::uint64_t sobol_seed_;
    std::uint32_t sobol_index_;         // Of the sample that is at work.
    std::uint32_t sobol_sequence_ = 0;  // The sequence that it takes its next point from.
};

}  // namespace lt
