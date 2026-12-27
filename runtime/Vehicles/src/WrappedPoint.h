#pragma once

#include <functional>

#include "SheetMesh.h"

namespace MakersDozen::Vehicles {

/// A corner of a plan that runs from the middle of an end to a side, between an ellipse and a rectangle. `m_across` and
/// `m_along` go from (0, 1) at the middle of the end to (1, 0) at the side.
struct CornerPoint {
    float m_across = 0.0f;
    float m_along = 0.0f;
};

/// The point at `share` of the way around a corner; `squareness` is the exponent of its curve.
[[nodiscard]] CornerPoint cornerAt(float share, float squareness) noexcept;

/// The share of the way around a corner at which `m_along` is `along`, from 0 to 1.
[[nodiscard]] float shareAlong(float along, float squareness) noexcept;

/// A stretch of numbers that a surface is smooth over.
struct Stretch {
    float m_first = 0.0f;
    float m_last = 1.0f;
};

/// The point of `surface` at `u` and `v`, with the normal that points the same way as `outwards`. The surface is only
/// looked at inside the two stretches.
[[nodiscard]] SheetPoint surfacePoint(
    const std::function<Junk::Core::Vec3(float, float)>& surface,
    float u,
    float v,
    Stretch across,
    Stretch down,
    const Junk::Core::Vec3& outwards);

}  // namespace MakersDozen::Vehicles
