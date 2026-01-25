#include "core/sampler.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <string>

namespace lt {
namespace {

// In the order of SamplePattern.
constexpr std::array<std::string_view, 3> pattern_names{"grid", "jittered", "random"};

// The unit direction that is so high above the plane z = 0 and so far around the z axis,
// where 1 is all the way around.
Vec3 direction_at(double height, double around)
{
    const double radius = std::sqrt(std::max(0.0, 1.0 - height * height));
    const double angle = 2.0 * std::numbers::pi * around;
    return {radius * std::cos(angle), radius * std::sin(angle), height};
}

}  // namespace

Rng::Rng(std::uint64_t seed, std::uint64_t stream)
    : increment_((stream << 1) | 1)
{
    next();
    state_ += seed;
    next();
}

std::uint32_t Rng::next()
{
    const std::uint64_t state = state_;
    state_ = state * 6364136223846793005u + increment_;
    const auto shifted = static_cast<std::uint32_t>(((state >> 18) ^ state) >> 27);
    return std::rotr(shifted, static_cast<int>(state >> 59));
}

double Rng::uniform()
{
    return next() / 4294967296.0;
}

std::uint64_t mix_bits(std::uint64_t bits)
{
    bits = (bits ^ (bits >> 30)) * 0xbf58476d1ce4e5b9u;
    bits = (bits ^ (bits >> 27)) * 0x94d049bb133111ebu;
    return bits ^ (bits >> 31);
}

std::span<const std::string_view> sample_pattern_names()
{
    return pattern_names;
}

SamplePattern parse_sample_pattern(std::string_view name)
{
    const auto found = std::find(pattern_names.begin(), pattern_names.end(), name);
    if (found == pattern_names.end()) {
        throw std::invalid_argument("Unknown sample pattern '" + std::string{name} + "'");
    }
    return static_cast<SamplePattern>(found - pattern_names.begin());
}

int grid_side(int samples)
{
    if (samples < 1) {
        return 0;
    }

    // The square of the side of the largest number does not fit into an int.
    const std::int64_t side = std::lround(std::sqrt(samples));
    return side * side == samples ? static_cast<int>(side) : 0;
}

Vec2 unit_square_to_unit_disk(double x, double y)
{
    // The same point in the square from -1 to 1, whose centre is the centre of the disk.
    const double a = 2.0 * x - 1.0;
    const double b = 2.0 * y - 1.0;
    if (a == 0.0 && b == 0.0) {
        return {};
    }

    // The larger of the two is the radius, and the other says how far along a quarter
    // of the circle the angle is.
    constexpr double eighth_turn = std::numbers::pi / 4.0;
    if (std::abs(a) > std::abs(b)) {
        const double radius = a;
        const double angle = eighth_turn * (b / a);  // From the x axis.
        return {radius * std::cos(angle), radius * std::sin(angle)};
    }
    const double radius = b;
    const double angle = eighth_turn * (a / b);  // From the y axis.
    return {radius * std::sin(angle), radius * std::cos(angle)};
}

Vec3 unit_square_to_hemisphere(double x, double y)
{
    // A band around a sphere is as large as it is high, as Archimedes found. So the
    // height can be any from 0 to 1, each as likely.
    return direction_at(x, y);
}

Vec3 unit_square_to_cosine_hemisphere(double x, double y)
{
    // Seen from above, a patch of the hemisphere is smaller by the cosine of its angle to
    // +z. So points that are evenly spread on the disk are that much closer on the
    // hemisphere.
    const Vec2 disk = unit_square_to_unit_disk(x, y);
    const double height = std::sqrt(std::max(0.0, 1.0 - disk.x * disk.x - disk.y * disk.y));
    return {disk.x, disk.y, height};
}

Vec3 unit_square_to_lobe(double x, double y, double exponent)
{
    // Of all the directions, those below some height are a share of that height to the
    // power exponent + 1. x is that share, so the height is its root.
    return direction_at(std::pow(x, 1.0 / (exponent + 1.0)), y);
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
