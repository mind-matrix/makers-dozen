#pragma once

#include <array>

#include "MakersDozen/Vehicles/VehiclePlace.h"
#include "MakersDozen/Vehicles/VehicleRig.h"

namespace MakersDozen::Driving {

/// Rows with two oars, or paddles with a blade at each side in turn.
class Strokes final {
public:
    explicit Strokes(Vehicles::StrokeKind kind) noexcept;

    /// Goes on for `seconds` with the effort `left` and `right` on the two sides, from -1 for full strokes backwards to
    /// 1 for full ones forwards.
    void advance(float left, float right, float seconds) noexcept;

    /// How hard the blades push the boat at the left and at the right at this moment, against how hard they do on
    /// average with a full effort; negative for backwards.
    [[nodiscard]] const std::array<float, 2>& pushes() const noexcept;
    [[nodiscard]] const std::array<Vehicles::OarPlace, 2>& oars() const noexcept;

private:
    Vehicles::StrokeKind m_kind = Vehicles::StrokeKind::NONE;
    /// How far the stroke is, in radians: the blades are in the water in its first half, or that at the left is.
    float m_phase = 0.0f;
    /// How much of a stroke each side does now.
    std::array<float, 2> m_efforts{};
    std::array<float, 2> m_pushes{};
    std::array<Vehicles::OarPlace, 2> m_oars{};
};

}  // namespace MakersDozen::Driving
