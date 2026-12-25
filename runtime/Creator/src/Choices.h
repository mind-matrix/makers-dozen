#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace MakersDozen::Creator {

/// The enumerator of `Choice` closest to `value`.
template <typename Choice>
[[nodiscard]] Choice choiceOf(double value) noexcept {
    const double last = static_cast<double>(Choice::COUNT) - 1.0;
    return static_cast<Choice>(std::clamp(std::round(value), 0.0, last));
}

/// The colour 0xRRGGBB closest to `value`.
[[nodiscard]] inline std::uint32_t colourOf(double value) noexcept {
    return static_cast<std::uint32_t>(std::clamp(std::round(value), 0.0, static_cast<double>(0xFFFFFF)));
}

}  // namespace MakersDozen::Creator
