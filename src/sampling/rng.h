#pragma once

#include <cstdint>

namespace lt {

// A PCG32 random number generator, the XSH RR kind from pcg-random.org. It
// gives the same numbers on every compiler, which the standard library's
// distributions do not.
class Rng {
public:
    explicit Rng(std::uint64_t seed, std::uint64_t stream = 0);

    // Any 32-bit number, all equally likely.
    std::uint32_t next();

    // A number from 0 up to, and not including, 1.
    double uniform();

private:
    std::uint64_t state_ = 0;
    std::uint64_t increment_;
};

// Scramble a number so that close numbers end up far apart, as SplitMix64
// does. Two numbers never give the same result. Use it to make seeds.
std::uint64_t mix_bits(std::uint64_t bits);

}  // namespace lt
