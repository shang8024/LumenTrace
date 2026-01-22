#include "support.h"

#include "sampling/rng.h"
#include "sampling/sampler.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string_view>
#include <vector>

using namespace lt;
using test::nearly_equal;

namespace {

// Where the samples of a square are.
std::vector<Vec3> sample_points(SamplePattern pattern, int side, std::uint64_t seed = 1)
{
    std::vector<Vec3> points;
    Sampler sampler(pattern, seed);
    sampler.sample_square(side, [&](double x, double y) { points.push_back({x, y, 0.0}); });
    return points;
}

// How many cells of a grid have no point in them.
int empty_cells(const std::vector<Vec3>& points, int side)
{
    std::vector<int> count(static_cast<std::size_t>(side * side), 0);
    for (const Vec3 point : points) {
        REQUIRE(point.x >= 0.0 && point.x < 1.0 && point.y >= 0.0 && point.y < 1.0);
        const int column = static_cast<int>(point.x * side);
        const int row = static_cast<int>(point.y * side);
        ++count[static_cast<std::size_t>(row * side + column)];
    }
    return static_cast<int>(std::count(count.begin(), count.end(), 0));
}

}  // namespace

TEST_CASE("rng: the numbers are those of the reference program")
{
    // The first six outputs of pcg32-demo, from pcg-random.org.
    Rng rng(42, 54);
    for (const std::uint32_t expected :
         {0xa15c02b7u, 0x7b47f409u, 0xba1d3330u, 0x83d2f293u, 0xbfa4784bu, 0xcbed606eu}) {
        CHECK(rng.next() == expected);
    }
}

TEST_CASE("rng: uniform numbers fill the range from 0 to 1")
{
    // 100,000 numbers have a mean of 1/2 and a variance of 1/12, give or take
    // 0.0009 and 0.0002. The seed is fixed, so this passes always or never.
    const int count = 100000;
    Rng rng(1);
    double sum = 0.0;
    double squares = 0.0;
    double lowest = 1.0;
    double highest = 0.0;
    for (int i = 0; i < count; ++i) {
        const double value = rng.uniform();
        sum += value;
        squares += value * value;
        lowest = std::min(lowest, value);
        highest = std::max(highest, value);
    }
    const double mean = sum / count;
    CHECK_NEAR(mean, 0.5, 0.003);
    CHECK_NEAR(squares / count - mean * mean, 1.0 / 12.0, 0.001);
    CHECK(lowest >= 0.0);
    CHECK(lowest < 0.001);
    CHECK(highest < 1.0);
    CHECK(highest > 0.999);

    Rng first(7, 3);
    Rng second(7, 3);
    CHECK_NEAR(first.uniform(), second.next() / 4294967296.0, 0.0);
}

TEST_CASE("rng: another seed or stream gives other numbers")
{
    const auto equal_numbers = [](Rng a, Rng b) {
        int count = 0;
        for (int i = 0; i < 1000; ++i) {
            count += a.next() == b.next() ? 1 : 0;
        }
        return count;
    };
    CHECK(equal_numbers(Rng(1), Rng(1)) == 1000);
    CHECK(equal_numbers(Rng(1), Rng(2)) < 3);
    CHECK(equal_numbers(Rng(1, 1), Rng(1, 2)) < 3);
}

TEST_CASE("mix_bits: the result is that of SplitMix64")
{
    // The first two outputs of SplitMix64 from the state 0, which it moves on
    // by 0x9e3779b97f4a7c15 each time.
    CHECK(mix_bits(0x9e3779b97f4a7c15u) == 0xe220a8397b1dcdafu);
    CHECK(mix_bits(0x3c6ef372fe94f82au) == 0x6e789e6aa1b965f4u);
}

TEST_CASE("sampler: regular samples are at the centres of a grid's cells")
{
    const std::vector<Vec3> points = sample_points(SamplePattern::regular, 2);
    REQUIRE(points.size() == 4);
    CHECK(nearly_equal(points[0], {0.25, 0.25, 0}, 0.0));
    CHECK(nearly_equal(points[1], {0.75, 0.25, 0}, 0.0));
    CHECK(nearly_equal(points[2], {0.25, 0.75, 0}, 0.0));
    CHECK(nearly_equal(points[3], {0.75, 0.75, 0}, 0.0));
    CHECK(empty_cells(sample_points(SamplePattern::regular, 32), 32) == 0);
}

TEST_CASE("sampler: there is one jittered sample in each cell, all over it")
{
    const std::vector<Vec3> points = sample_points(SamplePattern::jittered, 32);
    CHECK(points.size() == 1024);
    CHECK(empty_cells(points, 32) == 0);

    // Their places in their cells. Those across say nothing about those up.
    double sum_x = 0.0;
    double sum_y = 0.0;
    double squares = 0.0;
    double products = 0.0;
    for (const Vec3 point : points) {
        const double x = point.x * 32.0 - std::floor(point.x * 32.0) - 0.5;
        const double y = point.y * 32.0 - std::floor(point.y * 32.0) - 0.5;
        sum_x += x;
        sum_y += y;
        squares += x * x + y * y;
        products += x * y;
    }
    CHECK_NEAR(sum_x / 1024.0, 0.0, 0.03);
    CHECK_NEAR(sum_y / 1024.0, 0.0, 0.03);
    CHECK_NEAR(squares / 2048.0, 1.0 / 12.0, 0.005);
    CHECK_NEAR(products / 1024.0, 0.0, 0.008);

    const Vec3 other = sample_points(SamplePattern::jittered, 32, 2).at(0);
    CHECK(!nearly_equal(other, points.at(0), 1e-6));
}

TEST_CASE("sampler: random samples are anywhere")
{
    // Of 1024 cells, 1024 random points leave a share of 1 / e empty, which is 377
    // give or take 10.
    const std::vector<Vec3> points = sample_points(SamplePattern::random, 32);
    CHECK(points.size() == 1024);
    const int empty = empty_cells(points, 32);
    CHECK(empty > 337);
    CHECK(empty < 417);
}

TEST_CASE("sampler: a single sample is in the centre unless it is random")
{
    for (const std::uint64_t seed : {1u, 2u}) {
        CHECK(nearly_equal(sample_points(SamplePattern::regular, 1, seed).at(0), {0.5, 0.5, 0},
                           0.0));
        CHECK(nearly_equal(sample_points(SamplePattern::jittered, 1, seed).at(0), {0.5, 0.5, 0},
                           0.0));
        CHECK(!nearly_equal(sample_points(SamplePattern::random, 1, seed).at(0), {0.5, 0.5, 0},
                            1e-3));
    }
}

TEST_CASE("sampler: each pattern has a name")
{
    CHECK(sample_pattern("regular") == SamplePattern::regular);
    CHECK(sample_pattern("jittered") == SamplePattern::jittered);
    CHECK(sample_pattern("random") == SamplePattern::random);
    CHECK_THROWS_AS(sample_pattern("Random"), std::invalid_argument);
    CHECK(sample_pattern_names().size() == 3);
    for (const std::string_view name : sample_pattern_names()) {
        static_cast<void>(sample_pattern(name));
    }
}
