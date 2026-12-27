#pragma once

#include <limits>

#include "Junk/Core/Transform.h"
#include "MakersDozen/Driving/DrivenVehicle.h"

namespace MakersDozen::VehicleGame {

/// A lane of a straight road along the z axis.
struct Lane {
    /// Where its middle is.
    float m_across = 0.0f;
    /// Whether vehicles on it go towards +z.
    bool m_goesAhead = true;
    /// How fast they go, in metres a second.
    float m_speed = 14.0f;
};

/// What a driver who stays in `lane` does with a vehicle that is at `body` and rolls at `speed` metres a second, with
/// `gap` metres of free road ahead of its middle.
[[nodiscard]] Driving::Controls laneControls(
    const Lane& lane,
    const Junk::Core::Transform& body,
    float speed,
    float gap = std::numeric_limits<float>::infinity());

}  // namespace MakersDozen::VehicleGame
