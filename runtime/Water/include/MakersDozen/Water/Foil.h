#pragma once

#include "Junk/Core/Vec3.h"

namespace MakersDozen::Water {

/// How heavy water and air are, in kilograms a cubic metre.
inline constexpr float WATER_DENSITY = 1000.0f;
inline constexpr float AIR_DENSITY = 1.22f;

/// Something flat that water or air flows past, such as a keel, a rudder or a sail.
struct Foil {
    /// In square metres.
    float m_area = 0.2f;
    /// How fast its lift grows with the angle to the flow, in one over radians.
    float m_slope = 3.6f;
    /// The angle in radians beyond which the flow no longer follows it.
    float m_stall = 0.30f;
    /// How much it holds back when it lies along the flow.
    float m_drag = 0.012f;
};

/// The force in newtons on `foil` when `flow`, in metres a second, passes it: `along` points from its trailing edge to
/// its leading one, and `across` out of its face, both of length 1 and at right angles. `density` is in kilograms a
/// cubic metre.
[[nodiscard]] Junk::Core::Vec3 foilForce(
    const Foil& foil,
    const Junk::Core::Vec3& flow,
    const Junk::Core::Vec3& along,
    const Junk::Core::Vec3& across,
    float density) noexcept;

}  // namespace MakersDozen::Water
