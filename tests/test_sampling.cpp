#include "support.h"

#include "sampling/rng.h"

#include <algorithm>
#include <cstdint>

using namespace lt;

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
