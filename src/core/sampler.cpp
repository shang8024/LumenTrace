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
constexpr std::array<std::string_view, 4> pattern_names{"grid", "jittered", "random", "sobol"};

// The unit direction that is so high above the plane z = 0 and so far around the z axis,
// where 1 is all the way around.
Vec3 direction_at(double height, double around)
{
    const double radius = std::sqrt(std::max(0.0, 1.0 - height * height));
    const double angle = 2.0 * std::numbers::pi * around;
    return {radius * std::cos(angle), radius * std::sin(angle), height};
}

// The bits of a number in reverse order.
std::uint32_t reverse_bits(std::uint32_t bits)
{
    bits = (bits >> 16) | (bits << 16);
    bits = ((bits & 0xff00ff00u) >> 8) | ((bits & 0x00ff00ffu) << 8);
    bits = ((bits & 0xf0f0f0f0u) >> 4) | ((bits & 0x0f0f0f0fu) << 4);
    bits = ((bits & 0xccccccccu) >> 2) | ((bits & 0x33333333u) << 2);
    return ((bits & 0xaaaaaaaau) >> 1) | ((bits & 0x55555555u) << 1);
}

// The second coordinate of a point of Sobol's sequence, as a binary fraction, is made of
// direction numbers: each bit of the index that is set adds the number of its place,
// without carrying. The numbers belong to the polynomial x + 1: each is the one before
// it, added without carrying to itself moved one place to the right.
//
// The table has the sums for each value of each of the four bytes of an index:
// table[k][b] is the second coordinate for the index b << (8 * k).
using DirectionSums = std::array<std::array<std::uint32_t, 256>, 4>;

constexpr DirectionSums sum_directions()
{
    DirectionSums table{};
    std::uint32_t direction = 0x80000000u;
    for (std::size_t byte = 0; byte < 4; ++byte) {
        for (std::size_t bit = 0; bit < 8; ++bit) {
            // Every value of the byte that has this bit set.
            for (std::size_t value = 0; value < 256; ++value) {
                if (((value >> bit) & 1u) != 0) {
                    table[byte][value] ^= direction;
                }
            }
            direction ^= direction >> 1;
        }
    }
    return table;
}

constexpr DirectionSums direction_sums = sum_directions();

std::uint32_t sobol_second_coordinate(std::uint32_t index)
{
    return direction_sums[0][index & 0xffu] ^ direction_sums[1][(index >> 8) & 0xffu] ^
           direction_sums[2][(index >> 16) & 0xffu] ^ direction_sums[3][index >> 24];
}

// The number from 0 to 1 that a 32-bit binary fraction stands for.
double to_number(std::uint32_t fraction)
{
    return fraction / 4294967296.0;
}

// The hash of Laine and Karras. It changes each bit by the bits below it.
std::uint32_t laine_karras_hash(std::uint32_t bits, std::uint32_t seed)
{
    bits += seed;
    bits ^= bits * 0x6c50b47cu;
    bits ^= bits * 0xb82f1e52u;
    bits ^= bits * 0xc7afe638u;
    bits ^= bits * 0x8d22f6e6u;
    return bits;
}

// The point with a given index in a Sobol sequence that a seed has changed, as
// scrambled_sobol_point gives it. Each coordinate is worked out when it is asked for.
class ScrambledSobol {
public:
    // The seed becomes three of 32 bits: for the order of the points and for each
    // coordinate. mix_bits leaves 0 as it is, hence the 1.
    ScrambledSobol(std::uint32_t index, std::uint64_t seed)
        : seeds_(mix_bits(seed + 1)),
          place_(owen_scramble(index, static_cast<std::uint32_t>(seeds_)))
    {
    }

    double x() const
    {
        // The first coordinate of Sobol's point is its index in reverse order, and to
        // scramble starts with putting it in reverse order again.
        const auto seed = static_cast<std::uint32_t>(seeds_ >> 32);
        return to_number(reverse_bits(laine_karras_hash(place_, seed)));
    }

    double y() const
    {
        const auto seed = static_cast<std::uint32_t>(mix_bits(seeds_ + 1));
        return to_number(owen_scramble(sobol_second_coordinate(place_), seed));
    }

private:
    std::uint64_t seeds_;
    std::uint32_t place_;  // Which point of Sobol's sequence this is.
};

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

Vec2 sobol_point(std::uint32_t index)
{
    return {to_number(reverse_bits(index)), to_number(sobol_second_coordinate(index))};
}

std::uint32_t owen_scramble(std::uint32_t fraction, std::uint32_t seed)
{
    // Between two reversals, the hash changes each bit by the bits above it, which is
    // what swapping halves within halves does.
    return reverse_bits(laine_karras_hash(reverse_bits(fraction), seed));
}

Vec2 scrambled_sobol_point(std::uint32_t index, std::uint64_t seed)
{
    const ScrambledSobol point(index, seed);
    return {point.x(), point.y()};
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

double Sampler::next_sobol_number()
{
    return ScrambledSobol(sobol_index_, sobol_seed_ + sobol_sequence_++).x();
}

Vec2 Sampler::next_sobol_point()
{
    return scrambled_sobol_point(sobol_index_, sobol_seed_ + sobol_sequence_++);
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
