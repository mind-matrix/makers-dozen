#pragma once

#include "Junk/Core/Vec3.h"

namespace MakersDozen::Driving {

/// How a sail stands to the wind: a crew hauls it in until it draws best, or lets it out until it only flutters.
class SailTrim final {
public:
    /// A sail that swings out to `widest` radians to both sides, and is no closer to the middle than `closest` when it
    /// is hauled in.
    SailTrim(float closest, float widest) noexcept;

    /// Swings for `seconds` in a wind that passes the boat at `flow` metres a second, in the space of the boat, hauled
    /// in by `hauled`: 1 to draw best, 0 to hang loose.
    void advance(const Junk::Core::Vec3& flow, float hauled, float seconds) noexcept;

    /// How far its rear edge is out to the left, in radians.
    [[nodiscard]] float angle() const noexcept;
    /// How it bellies: 1 to the left, -1 to the right.
    [[nodiscard]] float fill() const noexcept;

private:
    float m_closest = 0.1f;
    float m_widest = 1.4f;
    float m_angle = 0.0f;
    float m_fill = 0.0f;
    /// The side that it is on: 1 for left, -1 for right.
    float m_side = 1.0f;
    float m_seconds = 0.0f;
};

}  // namespace MakersDozen::Driving
