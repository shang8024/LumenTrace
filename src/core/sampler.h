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

// A 2D Sobol point at index n. Aligned blocks of 2^m points stratify each dyadic grid of that size.
Vec2 sobol_point(std::uint32_t index);

// Owen scrambling of a 32-bit binary fraction.
// See Burley, "Practical Hash-based Owen Scrambling" (JCGT, 2020).
std::uint32_t owen_scramble(std::uint32_t fraction, std::uint32_t seed);

// Scramble both the index and the coordinates while preserving dyadic stratification.
Vec2 scrambled_sobol_point(std::uint32_t index, std::uint64_t seed);

// How many samples lie along a side of a square grid of so many samples: 4 for 16.
// It is 0 if their number is not a square.
int grid_side(int samples);

// Area-preserving concentric map from the unit square to the unit disk (Shirley and Chiu).
Vec2 unit_square_to_unit_disk(double x, double y);

// Sample the +z hemisphere uniformly in solid angle.
Vec3 unit_square_to_hemisphere(double x, double y);

// Sample the +z hemisphere with density cos(theta) / pi.
Vec3 unit_square_to_cosine_hemisphere(double x, double y);

// Sample around +z with density (exponent + 1) * cos(theta)^exponent / (2 * pi).
// The exponent must be non-negative.
Vec3 unit_square_to_lobe(double x, double y, double exponent);

class Sampler {
public:
    // Equal-sized Sobol passes with the same seed take successive blocks of one sequence.
    Sampler(SamplePattern pattern, std::uint64_t seed, int pass = 0)
        : pattern_(pattern),
          rng_(seed ^ mix_bits(static_cast<std::uint64_t>(pass))),
          sobol_seed_(mix_bits(seed + 1)),
          sobol_index_(static_cast<std::uint32_t>(pass))
    {
    }

    // Return a value in [0, 1). Sobol uses a separate sequence for each sampling step.
    double uniform()
    {
        return pattern_ == SamplePattern::sobol ? next_sobol_number() : rng_.uniform();
    }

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

    // Sobol draws at the same step across samples use one sequence, indexed by sample.
    double next_sobol_number();
    Vec2 next_sobol_point();

    // Calls visit() for each of count samples in turn. What it takes from this sampler
    // meanwhile belongs to that sample.
    template <typename Visit>
    void for_each_sobol_sample(int count, Visit visit)
    {
        // Nested samples take a consecutive Sobol block for each outer sample.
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
