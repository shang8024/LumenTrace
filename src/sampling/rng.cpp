#include "sampling/rng.h"

#include <bit>

namespace lt {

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

}  // namespace lt
