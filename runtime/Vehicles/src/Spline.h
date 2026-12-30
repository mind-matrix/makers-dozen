#pragma once

#include <array>

namespace MakersDozen::Vehicles {

/// The smooth curve through four values, `share` of the way from the second to the third. After Catmull and Rom, "A
/// Class of Local Interpolating Splines".
template <typename Value>
[[nodiscard]] Value splineAt(const std::array<Value, 4>& values, float share) {
    const float square = share * share;
    const float cube = square * share;
    return values[0] * (-0.5f * cube + square - 0.5f * share) + values[1] * (1.5f * cube - 2.5f * square + 1.0f) +
           values[2] * (-1.5f * cube + 2.0f * square + 0.5f * share) + values[3] * (0.5f * cube - 0.5f * square);
}

}  // namespace MakersDozen::Vehicles
