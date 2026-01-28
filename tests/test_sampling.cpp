#include "support.h"

#include "core/sampler.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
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
    sampler.sample_unit_square(side, [&](double x, double y) { points.push_back({x, y, 0.0}); });
    return points;
}

// Where the samples of two squares are.
struct PointPairs {
    std::vector<Vec3> first;
    std::vector<Vec3> second;
};

PointPairs sample_pairs(SamplePattern pattern, int side, std::uint64_t seed = 1)
{
    PointPairs points;
    Sampler sampler(pattern, seed);
    sampler.sample_two_unit_squares(side, [&](double x, double y, double u, double v) {
        points.first.push_back({x, y, 0.0});
        points.second.push_back({u, v, 0.0});
    });
    return points;
}

Vec3 on_disk(double x, double y)
{
    const Vec2 point = unit_square_to_unit_disk(x, y);
    return {point.x, point.y, 0.0};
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

// Whether the points lie one in each cell of every grid that has as many cells as there
// are points, with a power of two of columns and of rows: 16 points in 1 * 16, 2 * 8,
// 4 * 4, 8 * 2 and 16 * 1 cells.
bool one_in_each_cell(const std::vector<Vec3>& points)
{
    const std::size_t cells = points.size();
    for (std::size_t columns = 1; columns <= cells; columns *= 2) {
        const std::size_t rows = cells / columns;
        std::vector<int> count(cells, 0);
        for (const Vec3 point : points) {
            REQUIRE(point.x >= 0.0 && point.x < 1.0 && point.y >= 0.0 && point.y < 1.0);
            const auto column = static_cast<std::size_t>(point.x * static_cast<double>(columns));
            const auto row = static_cast<std::size_t>(point.y * static_cast<double>(rows));
            ++count[row * columns + column];
        }
        if (std::count(count.begin(), count.end(), 1) != static_cast<std::ptrdiff_t>(cells)) {
            return false;
        }
    }
    return true;
}

// Whether the numbers lie one in each of as many equal parts of the range from 0 to 1.
bool one_in_each_part(std::vector<double> numbers)
{
    std::sort(numbers.begin(), numbers.end());
    const auto parts = static_cast<double>(numbers.size());
    for (std::size_t i = 0; i < numbers.size(); ++i) {
        if (std::floor(numbers[i] * parts) != static_cast<double>(i)) {
            return false;
        }
    }
    return true;
}

// So many points of a scrambled Sobol sequence, from a given index on.
std::vector<Vec3> scrambled_points(std::uint32_t first, std::uint32_t count, std::uint64_t seed)
{
    std::vector<Vec3> points;
    for (std::uint32_t i = 0; i < count; ++i) {
        const Vec2 point = scrambled_sobol_point(first + i, seed);
        points.push_back({point.x, point.y, 0.0});
    }
    return points;
}

// The bits of a number in reverse order.
std::uint32_t reversed(std::uint32_t bits)
{
    std::uint32_t result = 0;
    for (int i = 0; i < 32; ++i) {
        result = (result << 1) | ((bits >> i) & 1u);
    }
    return result;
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

TEST_CASE("sampler: the samples of a grid are at the centres of its cells")
{
    const std::vector<Vec3> points = sample_points(SamplePattern::grid, 2);
    REQUIRE(points.size() == 4);
    CHECK(nearly_equal(points[0], {0.25, 0.25, 0}, 0.0));
    CHECK(nearly_equal(points[1], {0.75, 0.25, 0}, 0.0));
    CHECK(nearly_equal(points[2], {0.25, 0.75, 0}, 0.0));
    CHECK(nearly_equal(points[3], {0.75, 0.75, 0}, 0.0));
    CHECK(empty_cells(sample_points(SamplePattern::grid, 32), 32) == 0);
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
        CHECK(nearly_equal(sample_points(SamplePattern::grid, 1, seed).at(0), {0.5, 0.5, 0}, 0.0));
        CHECK(nearly_equal(sample_points(SamplePattern::jittered, 1, seed).at(0), {0.5, 0.5, 0},
                           0.0));
        CHECK(!nearly_equal(sample_points(SamplePattern::random, 1, seed).at(0), {0.5, 0.5, 0},
                            1e-3));
    }
}

TEST_CASE("sampler: the samples of two squares are as those of one")
{
    for (const SamplePattern pattern : {SamplePattern::grid, SamplePattern::jittered}) {
        const PointPairs points = sample_pairs(pattern, 32);
        CHECK(points.first.size() == 1024);
        CHECK(empty_cells(points.first, 32) == 0);
        CHECK(empty_cells(points.second, 32) == 0);

        const PointPairs single = sample_pairs(pattern, 1);
        REQUIRE(single.first.size() == 1);
        CHECK(nearly_equal(single.first[0], {0.5, 0.5, 0}, 0.0));
        CHECK(nearly_equal(single.second[0], {0.5, 0.5, 0}, 0.0));
    }

    // If nothing is left to chance, the same places go together.
    const PointPairs grid = sample_pairs(SamplePattern::grid, 4);
    for (std::size_t i = 0; i < grid.first.size(); ++i) {
        CHECK(nearly_equal(grid.first[i], grid.second.at(i), 0.0));
    }

    const PointPairs points = sample_pairs(SamplePattern::random, 32);
    for (const std::vector<Vec3>& square : {points.first, points.second}) {
        const int empty = empty_cells(square, 32);
        CHECK(empty > 337);
        CHECK(empty < 417);
    }
}

TEST_CASE("sampler: the samples of two squares do not follow each other")
{
    // In which of 4 cells of the second square is the sample that goes with the top
    // left cell of the first? In each a quarter of the time: 100 times of 400, give
    // or take 9.
    std::vector<int> count(4, 0);
    for (std::uint64_t seed = 0; seed < 400; ++seed) {
        const Vec3 point = sample_pairs(SamplePattern::jittered, 2, seed).second.at(0);
        ++count[(point.x < 0.5 ? 0u : 1u) + (point.y < 0.5 ? 0u : 2u)];
    }
    for (const int times : count) {
        CHECK(times > 60);
        CHECK(times < 140);
    }

    // Nor do the others follow the first one. The way from a sample to the one that goes
    // with it is different each time. In each direction it can be up to one square long,
    // if it comes back in on the other side when it leaves the square. Of the 1024 ways,
    // 128 end in each eighth of that, give or take 11.
    const PointPairs points = sample_pairs(SamplePattern::jittered, 32);
    std::vector<int> right(8, 0);
    std::vector<int> down(8, 0);
    for (std::size_t i = 0; i < points.first.size(); ++i) {
        const Vec3 way = points.second[i] - points.first[i];
        ++right.at(static_cast<std::size_t>((way.x - std::floor(way.x)) * 8.0));
        ++down.at(static_cast<std::size_t>((way.y - std::floor(way.y)) * 8.0));
    }
    for (const std::vector<int>& counts : {right, down}) {
        for (const int samples : counts) {
            CHECK(samples > 80);
            CHECK(samples < 176);
        }
    }

    // Nor do their places in the cells.
    double products = 0.0;
    for (std::size_t i = 0; i < points.first.size(); ++i) {
        const double x = points.first[i].x * 32.0;
        const double u = points.second[i].x * 32.0;
        products += (x - std::floor(x) - 0.5) * (u - std::floor(u) - 0.5);
    }
    CHECK_NEAR(products / 1024.0, 0.0, 0.008);
}

TEST_CASE("sampler: each pattern has a name")
{
    CHECK(parse_sample_pattern("grid") == SamplePattern::grid);
    CHECK(parse_sample_pattern("jittered") == SamplePattern::jittered);
    CHECK(parse_sample_pattern("random") == SamplePattern::random);
    CHECK(parse_sample_pattern("sobol") == SamplePattern::sobol);
    CHECK_THROWS_AS(parse_sample_pattern("Random"), std::invalid_argument);
    CHECK(sample_pattern_names().size() == 4);
    for (const std::string_view name : sample_pattern_names()) {
        static_cast<void>(parse_sample_pattern(name));
    }
}

TEST_CASE("sampler: single numbers come by chance under every pattern")
{
    // Under the sobol pattern too, as long as no square is being sampled.
    for (const SamplePattern pattern : {SamplePattern::grid, SamplePattern::jittered,
                                        SamplePattern::random, SamplePattern::sobol}) {
        Sampler sampler(pattern, 1);
        Sampler same(pattern, 1);
        Sampler other(pattern, 2);
        double sum = 0.0;
        int same_as_other = 0;
        for (int i = 0; i < 1000; ++i) {
            const double number = sampler.uniform();
            REQUIRE(number >= 0.0 && number < 1.0);
            CHECK(same.uniform() == number);
            same_as_other += other.uniform() == number ? 1 : 0;
            sum += number;
        }

        // 1000 numbers have a mean of 1/2, give or take 0.009.
        CHECK_NEAR(sum / 1000.0, 0.5, 0.04);
        CHECK(same_as_other == 0);
    }
}

TEST_CASE("sampler: a point of the unit square is two single numbers")
{
    for (const SamplePattern pattern :
         {SamplePattern::grid, SamplePattern::jittered, SamplePattern::random}) {
        Sampler points(pattern, 3);
        Sampler numbers(pattern, 3);
        for (int i = 0; i < 100; ++i) {
            const Vec2 point = points.unit_square_point();
            CHECK(point.x == numbers.uniform());
            CHECK(point.y == numbers.uniform());
        }
    }
}

TEST_CASE("sobol: the first points are those of the sequence")
{
    // The first coordinate halves the gaps that are left. The second goes to the same
    // places in another order.
    const double expected[8][2] = {{0.0, 0.0},     {0.5, 0.5},     {0.25, 0.75},   {0.75, 0.25},
                                   {0.125, 0.625}, {0.625, 0.125}, {0.375, 0.375}, {0.875, 0.875}};
    for (std::uint32_t i = 0; i < 8; ++i) {
        const Vec2 point = sobol_point(i);
        CHECK(point.x == expected[i][0]);
        CHECK(point.y == expected[i][1]);
    }

    // The last point that an index of 32 bits can name.
    const Vec2 last = sobol_point(0xffffffffu);
    CHECK(last.x == 4294967295.0 / 4294967296.0);
    CHECK(last.y >= 0.0);
    CHECK(last.y < 1.0);
}

TEST_CASE("sobol: each run of a power of two points has one in each cell")
{
    for (const std::uint32_t count : {2u, 8u, 16u, 64u, 128u, 1024u}) {
        for (const std::uint32_t run : {0u, 1u, 5u, 1000u}) {
            std::vector<Vec3> points;
            for (std::uint32_t i = 0; i < count; ++i) {
                const Vec2 point = sobol_point(run * count + i);
                points.push_back({point.x, point.y, 0.0});
            }
            CHECK(one_in_each_cell(points));
        }
    }
}

TEST_CASE("owen scramble: the values are those in the paper")
{
    // Table 1 of Burley's paper lists the hash of Laine and Karras for the seed
    // 0x552553bc. owen_scramble is that hash between two bit reversals.
    const auto hashed = [](std::uint32_t bits) {
        return reversed(owen_scramble(reversed(bits), 0x552553bcu));
    };
    CHECK(hashed(0x00000000u) == 0x71b1c2acu);
    CHECK(hashed(0x80000000u) == 0xf1b1c2acu);
    CHECK(hashed(0x40000000u) == 0xb1b1c2acu);
    CHECK(hashed(0xc0000000u) == 0x31b1c2acu);
    CHECK(hashed(0x20000000u) == 0xd1b1c2acu);
    CHECK(hashed(0x10000000u) == 0xc1b1c2acu);
    CHECK(hashed(0xf0000000u) == 0x61b1c2acu);
}

TEST_CASE("owen scramble: numbers that share a part of the range still share one")
{
    // Cut the range into 2, 16 or 1024 equal parts. All numbers of one part go to one
    // part, and no two parts go to the same.
    for (const std::uint32_t seed : {1u, 2u, 0xdeadbeefu}) {
        for (const int bits : {1, 4, 10}) {
            const int shift = 32 - bits;
            const std::uint32_t parts = 1u << bits;
            std::vector<int> taken(parts, 0);
            for (std::uint32_t part = 0; part < parts; ++part) {
                const std::uint32_t low = part << shift;
                const std::uint32_t high = low | (0xffffffffu >> bits);
                const std::uint32_t middle = low | (0x9e3779b9u >> bits);
                const std::uint32_t goes_to = owen_scramble(low, seed) >> shift;
                CHECK(owen_scramble(high, seed) >> shift == goes_to);
                CHECK(owen_scramble(middle, seed) >> shift == goes_to);
                ++taken[goes_to];
            }
            CHECK(std::count(taken.begin(), taken.end(), 1) == static_cast<std::ptrdiff_t>(parts));
        }
    }

    // No two numbers go to the same number.
    std::vector<std::uint32_t> results;
    for (std::uint32_t number = 0; number < 4096; ++number) {
        results.push_back(owen_scramble(number * 0x00100000u, 7));
    }
    std::sort(results.begin(), results.end());
    CHECK(std::adjacent_find(results.begin(), results.end()) == results.end());
}

TEST_CASE("owen scramble: a number can end up anywhere")
{
    // One number under 4096 seeds: 256 times in each sixteenth of the range, give or
    // take 15.
    for (const std::uint32_t number : {0u, 0x80000000u, 0x12345678u, 0xffffffffu}) {
        std::vector<int> count(16, 0);
        for (std::uint64_t i = 0; i < 4096; ++i) {
            const auto seed = static_cast<std::uint32_t>(mix_bits(i + 1));
            ++count[owen_scramble(number, seed) >> 28];
        }
        for (const int times : count) {
            CHECK(times > 190);
            CHECK(times < 322);
        }
    }
}

TEST_CASE("sobol: scrambled points are still one in each cell")
{
    for (std::uint64_t seed = 0; seed < 20; ++seed) {
        for (const std::uint32_t count : {4u, 16u, 32u, 256u}) {
            // The first points, and a later run of as many.
            CHECK(one_in_each_cell(scrambled_points(0, count, seed)));
            CHECK(one_in_each_cell(scrambled_points(3 * count, count, seed)));
        }
    }

    // 1024 scrambled points leave no cell of 32 * 32 empty, where random ones leave 377.
    CHECK(empty_cells(scrambled_points(0, 1024, 5), 32) == 0);
}

TEST_CASE("sobol: a seed gives its own points in its own order")
{
    const std::vector<Vec3> points = scrambled_points(0, 16, 1);
    const std::vector<Vec3> same = scrambled_points(0, 16, 1);
    const std::vector<Vec3> other = scrambled_points(0, 16, 2);
    for (std::size_t i = 0; i < points.size(); ++i) {
        CHECK(nearly_equal(points[i], same[i], 0.0));
        CHECK(!nearly_equal(points[i], other[i], 1e-6));
    }

    // The first point is anywhere, each place as likely: over 4000 seeds its coordinates
    // have a mean of 1/2, give or take 0.005, and say nothing about each other. And it
    // is in the left half 2000 times, give or take 32.
    double sum_x = 0.0;
    double sum_y = 0.0;
    double products = 0.0;
    int left = 0;
    for (std::uint64_t seed = 0; seed < 4000; ++seed) {
        const Vec2 point = scrambled_sobol_point(0, seed);
        sum_x += point.x;
        sum_y += point.y;
        products += (point.x - 0.5) * (point.y - 0.5);
        left += point.x < 0.5 ? 1 : 0;
    }
    CHECK_NEAR(sum_x / 4000.0, 0.5, 0.02);
    CHECK_NEAR(sum_y / 4000.0, 0.5, 0.02);
    CHECK_NEAR(products / 4000.0, 0.0, 0.006);
    CHECK(left > 1870);
    CHECK(left < 2130);

    // The order: which of the first 16 points is in the lowest sixteenth of the first
    // coordinate differs from seed to seed. Over 1600 seeds it is each index 100 times,
    // give or take 10.
    std::vector<int> lowest(16, 0);
    for (std::uint64_t seed = 0; seed < 1600; ++seed) {
        for (std::uint32_t i = 0; i < 16; ++i) {
            if (scrambled_sobol_point(i, seed).x < 1.0 / 16.0) {
                ++lowest[i];
            }
        }
    }
    for (const int times : lowest) {
        CHECK(times > 60);
        CHECK(times < 140);
    }
}

TEST_CASE("sampler: Sobol samples of a square are one in each cell")
{
    for (const std::uint64_t seed : {1u, 2u, 3u}) {
        CHECK(one_in_each_cell(sample_points(SamplePattern::sobol, 4, seed)));
        CHECK(one_in_each_cell(sample_points(SamplePattern::sobol, 16, seed)));
    }

    // Any number of samples will do, and a single one is anywhere.
    CHECK(sample_points(SamplePattern::sobol, 3).size() == 9);
    CHECK(!nearly_equal(sample_points(SamplePattern::sobol, 1, 1).at(0), {0.5, 0.5, 0}, 1e-3));
    CHECK(!nearly_equal(sample_points(SamplePattern::sobol, 4, 1).at(0),
                        sample_points(SamplePattern::sobol, 4, 2).at(0), 1e-6));

    // Of two squares, each has one in each cell, and the samples that go together have
    // nothing to do with each other.
    const PointPairs pairs = sample_pairs(SamplePattern::sobol, 32);
    CHECK(one_in_each_cell(pairs.first));
    CHECK(one_in_each_cell(pairs.second));
    double products = 0.0;
    for (std::size_t i = 0; i < pairs.first.size(); ++i) {
        products += (pairs.first[i].x - 0.5) * (pairs.second[i].x - 0.5);
    }
    CHECK_NEAR(products / 1024.0, 0.0, 0.011);
}

TEST_CASE("sampler: what Sobol samples ask for at the same step is spread evenly")
{
    // Each of 64 samples asks for a number, then for a point, then for a number again.
    Sampler sampler(SamplePattern::sobol, 5);
    std::vector<double> first;
    std::vector<Vec3> points;
    std::vector<double> last;
    sampler.sample_unit_square(8, [&](double, double) {
        first.push_back(sampler.uniform());
        const Vec2 point = sampler.unit_square_point();
        points.push_back({point.x, point.y, 0.0});
        last.push_back(sampler.uniform());
    });
    REQUIRE(first.size() == 64);
    CHECK(one_in_each_part(first));
    CHECK(one_in_each_cell(points));
    CHECK(one_in_each_part(last));

    // What one sample gets at one step says nothing about what it gets at another: over
    // 1024 samples, the product of two such numbers, each less 1/2, has a mean of 0,
    // give or take 0.0026.
    Sampler many(SamplePattern::sobol, 6);
    double products = 0.0;
    many.sample_unit_square(32, [&](double, double) {
        const double one = many.uniform();
        const double other = many.uniform();
        products += (one - 0.5) * (other - 0.5);
    });
    CHECK_NEAR(products / 1024.0, 0.0, 0.011);
}

TEST_CASE("sampler: Sobol samples of a sample are fresh points each time")
{
    // Each of 4 samples of a square samples a square of its own with 16 points, as the
    // rays through a pixel do with a lamp. Each gets 16 points with one in each cell, and
    // the 64 points together have one in each cell too.
    Sampler sampler(SamplePattern::sobol, 7);
    std::vector<Vec3> all;
    std::vector<double> after;
    sampler.sample_unit_square(2, [&](double, double) {
        std::vector<Vec3> own;
        std::vector<double> inside;
        sampler.sample_unit_square(4, [&](double x, double y) {
            own.push_back({x, y, 0.0});
            inside.push_back(sampler.uniform());
        });
        CHECK(own.size() == 16);
        CHECK(one_in_each_cell(own));
        CHECK(one_in_each_part(inside));
        all.insert(all.end(), own.begin(), own.end());

        // What the sample asks for next has not been given to its own samples.
        const double next = sampler.uniform();
        CHECK(std::find(inside.begin(), inside.end(), next) == inside.end());
        after.push_back(next);
    });
    CHECK(all.size() == 64);
    CHECK(one_in_each_cell(all));
    CHECK(one_in_each_part(after));
}

TEST_CASE("hemisphere: the first number is the height and the second goes around")
{
    CHECK(nearly_equal(unit_square_to_hemisphere(1.0, 0.0), {0, 0, 1}, 0.0));
    CHECK(nearly_equal(unit_square_to_hemisphere(0.0, 0.0), {1, 0, 0}, 0.0));
    CHECK(nearly_equal(unit_square_to_hemisphere(0.0, 0.25), {0, 1, 0}, 1e-15));
    CHECK(nearly_equal(unit_square_to_hemisphere(0.0, 0.5), {-1, 0, 0}, 1e-15));
    CHECK(nearly_equal(unit_square_to_hemisphere(0.6, 0.75), {0, -0.8, 0.6}, 1e-15));

    for (const Vec3 point : sample_points(SamplePattern::jittered, 16)) {
        const Vec3 direction = unit_square_to_hemisphere(point.x, point.y);
        CHECK_NEAR(length(direction), 1.0, 1e-15);
        CHECK(direction.z >= 0.0);
    }
}

TEST_CASE("hemisphere: what has the same size in the square has the same size on it")
{
    // The square has an area of 1 and the hemisphere one of 2 pi, so everything grows
    // by 2 pi.
    const double step = 1e-6;
    for (const double x : {0.04, 0.2, 0.46, 0.61, 0.97}) {
        for (const double y : {0.09, 0.33, 0.5, 0.82}) {
            const Vec3 up = unit_square_to_hemisphere(x + step, y) -
                            unit_square_to_hemisphere(x - step, y);
            const Vec3 around = unit_square_to_hemisphere(x, y + step) -
                                unit_square_to_hemisphere(x, y - step);
            CHECK_NEAR(length(cross(up, around)) / (4.0 * step * step), 2.0 * std::numbers::pi,
                       1e-5);
        }
    }
}

TEST_CASE("cosine hemisphere: the middle of the square is the top and its edge the horizon")
{
    CHECK(nearly_equal(unit_square_to_cosine_hemisphere(0.5, 0.5), {0, 0, 1}, 0.0));
    CHECK(nearly_equal(unit_square_to_cosine_hemisphere(1.0, 0.5), {1, 0, 0}, 1e-15));
    CHECK(nearly_equal(unit_square_to_cosine_hemisphere(0.5, 0.0), {0, -1, 0}, 1e-15));

    // Half way to the edge is half way out on the disk, and sqrt(1 - 1/4) high.
    CHECK(nearly_equal(unit_square_to_cosine_hemisphere(0.25, 0.5), {-0.5, 0, std::sqrt(0.75)},
                       1e-15));

    for (const Vec3 point : sample_points(SamplePattern::jittered, 16)) {
        const Vec3 direction = unit_square_to_cosine_hemisphere(point.x, point.y);
        CHECK_NEAR(length(direction), 1.0, 1e-15);
        CHECK(direction.z >= 0.0);
    }
}

TEST_CASE("cosine hemisphere: directions are as close together as their cosine is large")
{
    // A small patch of the square becomes a patch of the hemisphere that is pi / cos
    // times as large, where cos is the height of the direction. So the directions there
    // have a density of cos / pi.
    const double step = 1e-6;
    for (const double x : {0.04, 0.2, 0.46, 0.61, 0.97}) {
        for (const double y : {0.09, 0.33, 0.5, 0.82}) {
            const Vec3 across = unit_square_to_cosine_hemisphere(x + step, y) -
                                unit_square_to_cosine_hemisphere(x - step, y);
            const Vec3 up = unit_square_to_cosine_hemisphere(x, y + step) -
                            unit_square_to_cosine_hemisphere(x, y - step);
            const double cosine = unit_square_to_cosine_hemisphere(x, y).z;
            CHECK_NEAR(length(cross(across, up)) / (4.0 * step * step) * cosine,
                       std::numbers::pi, 1e-4);
        }
    }
}

TEST_CASE("lobe: the first number is the height and the second goes around")
{
    CHECK(nearly_equal(unit_square_to_lobe(1.0, 0.0, 10.0), {0, 0, 1}, 0.0));
    CHECK(nearly_equal(unit_square_to_lobe(0.0, 0.0, 10.0), {1, 0, 0}, 0.0));
    CHECK(nearly_equal(unit_square_to_lobe(0.0, 0.25, 10.0), {0, 1, 0}, 1e-15));

    // The height is the first number to the power 1 / (exponent + 1): 0.6 for 0.216 and
    // an exponent of 2.
    CHECK(nearly_equal(unit_square_to_lobe(0.216, 0.75, 2.0), {0, -0.8, 0.6}, 1e-15));

    // An exponent of 0 gives the whole hemisphere, evenly.
    for (const Vec3 point : sample_points(SamplePattern::jittered, 4)) {
        CHECK(nearly_equal(unit_square_to_lobe(point.x, point.y, 0.0),
                           unit_square_to_hemisphere(point.x, point.y), 1e-15));
    }

    for (const double exponent : {0.0, 1.0, 8.0, 50.0}) {
        for (const Vec3 point : sample_points(SamplePattern::jittered, 16)) {
            const Vec3 direction = unit_square_to_lobe(point.x, point.y, exponent);
            CHECK_NEAR(length(direction), 1.0, 1e-15);
            CHECK(direction.z >= 0.0);
        }
    }
}

TEST_CASE("lobe: directions are as close together as a power of their cosine is large")
{
    // A small patch of the square becomes a patch of the hemisphere that is
    // 2 pi / (exponent + 1) / cos^exponent times as large, where cos is the height of the
    // direction. So the directions there have a density of
    // (exponent + 1) / (2 pi) * cos^exponent.
    const double step = 1e-6;
    for (const double exponent : {0.0, 1.0, 8.0, 50.0}) {
        for (const double x : {0.04, 0.2, 0.46, 0.61, 0.97}) {
            for (const double y : {0.09, 0.33, 0.5, 0.82}) {
                const Vec3 up = unit_square_to_lobe(x + step, y, exponent) -
                                unit_square_to_lobe(x - step, y, exponent);
                const Vec3 around = unit_square_to_lobe(x, y + step, exponent) -
                                    unit_square_to_lobe(x, y - step, exponent);
                const double cosine = unit_square_to_lobe(x, y, exponent).z;
                CHECK_NEAR(length(cross(up, around)) / (4.0 * step * step) * (exponent + 1.0) *
                               std::pow(cosine, exponent),
                           2.0 * std::numbers::pi, 1e-4);
            }
        }
    }
}

TEST_CASE("disk: squares around the centre become circles")
{
    const double diagonal = std::sqrt(0.5);
    CHECK(nearly_equal(on_disk(0.5, 0.5), {0, 0, 0}, 0.0));
    CHECK(nearly_equal(on_disk(1.0, 0.5), {1, 0, 0}, 1e-15));
    CHECK(nearly_equal(on_disk(1.0, 1.0), {diagonal, diagonal, 0}, 1e-15));
    CHECK(nearly_equal(on_disk(0.5, 1.0), {0, 1, 0}, 1e-15));
    CHECK(nearly_equal(on_disk(0.0, 1.0), {-diagonal, diagonal, 0}, 1e-15));
    CHECK(nearly_equal(on_disk(0.0, 0.5), {-1, 0, 0}, 1e-15));
    CHECK(nearly_equal(on_disk(0.0, 0.0), {-diagonal, -diagonal, 0}, 1e-15));
    CHECK(nearly_equal(on_disk(0.5, 0.0), {0, -1, 0}, 1e-15));
    CHECK(nearly_equal(on_disk(1.0, 0.0), {diagonal, -diagonal, 0}, 1e-15));

    for (const double half_side : {0.1, 0.3, 0.5}) {
        for (const double along : {-0.9, -0.2, 0.7}) {
            const double a = 0.5 + half_side * along;
            CHECK_NEAR(length(on_disk(0.5 + half_side, a)), 2.0 * half_side, 1e-15);
            CHECK_NEAR(length(on_disk(0.5 - half_side, a)), 2.0 * half_side, 1e-15);
            CHECK_NEAR(length(on_disk(a, 0.5 + half_side)), 2.0 * half_side, 1e-15);
            CHECK_NEAR(length(on_disk(a, 0.5 - half_side)), 2.0 * half_side, 1e-15);
        }
    }
}

TEST_CASE("disk: what has the same size in the square has the same size on the disk")
{
    // The square has an area of 1 and the disk one of pi, so everything grows by pi.
    const double step = 1e-6;
    for (const double x : {0.04, 0.2, 0.46, 0.61, 0.97}) {
        for (const double y : {0.09, 0.33, 0.5, 0.82}) {
            const Vec3 across = on_disk(x + step, y) - on_disk(x - step, y);
            const Vec3 up = on_disk(x, y + step) - on_disk(x, y - step);
            CHECK_NEAR(cross(across, up).z / (4.0 * step * step), std::numbers::pi, 1e-6);
        }
    }
}
