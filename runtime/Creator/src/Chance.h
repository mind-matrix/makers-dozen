/// \file
/// What differs from person to person without a reason, but never for the same person.

#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace MakersDozen::Creator {

/// A number from 0 to 1 that seems random but is the same for the same `pattern` and `of`.
[[nodiscard]] inline float chance(float pattern, std::size_t of) {
    std::uint64_t bits = static_cast<std::uint64_t>(std::llround(pattern * 65535.0f)) * 0x9E3779B97F4A7C15ull +
                         (static_cast<std::uint64_t>(of) + 1u) * 0xD1B54A32D192ED03ull;
    bits = (bits ^ (bits >> 30u)) * 0xBF58476D1CE4E5B9ull;
    bits = (bits ^ (bits >> 27u)) * 0x94D049BB133111EBull;
    bits ^= bits >> 31u;
    return static_cast<float>(bits >> 40u) / 16777216.0f;
}

/// `chance` from -1 to 1.
[[nodiscard]] inline float either(float pattern, std::size_t of) {
    return chance(pattern, of) * 2.0f - 1.0f;
}

}  // namespace MakersDozen::Creator
