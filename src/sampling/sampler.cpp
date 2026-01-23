#include "sampling/sampler.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>

namespace lt {
namespace {

constexpr std::array<std::string_view, 3> names{"regular", "jittered", "random"};

}  // namespace

std::span<const std::string_view> sample_pattern_names()
{
    return names;
}

SamplePattern sample_pattern(std::string_view name)
{
    if (name == "regular") {
        return SamplePattern::regular;
    }
    if (name == "jittered") {
        return SamplePattern::jittered;
    }
    if (name == "random") {
        return SamplePattern::random;
    }
    throw std::invalid_argument("Unknown sample pattern '" + std::string{name} + "'");
}

int samples_per_side(int samples)
{
    if (samples < 1) {
        return 0;
    }
    const int side = static_cast<int>(std::lround(std::sqrt(samples)));
    return side * side == samples ? side : 0;
}

void Sampler::shuffle(std::vector<int>& numbers)
{
    // Choose each from those that are left.
    for (auto next = numbers.begin(); next != numbers.end(); ++next) {
        const double left = static_cast<double>(numbers.end() - next);
        std::iter_swap(next, next + static_cast<std::ptrdiff_t>(rng_.uniform() * left));
    }
}

}  // namespace lt
