#pragma once

#include "Hull.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "ShapeDraft.h"

namespace MakersDozen::Vehicles {

/// Where the people and the controls inside a vehicle are.
struct InteriorPlan {
    /// The hips of the driver and of the front passenger, and how far the backs of their seats lean back, in radians.
    Junk::Core::Vec3 m_driver{};
    Junk::Core::Vec3 m_passenger{};
    float m_frontLean = 0.0f;
    /// The middle of the back seat, when there is one, how far its back leans, and how far it reaches to each side.
    Junk::Core::Vec3 m_backSeat{};
    float m_backLean = 0.0f;
    float m_backReach = 0.0f;
    /// How high the backs of all seats are, against the usual height.
    float m_backHeight = 1.0f;
    bool m_hasBackSeat = false;
    /// The middle of the steering wheel and the way its column points, towards the driver.
    Junk::Core::Vec3 m_steeringWheel{};
    Junk::Core::Vec3 m_column{};
};

[[nodiscard]] InteriorPlan interiorOf(const VehicleRecipe& recipe, const VehicleFrame& frame);

/// Builds what is inside a body: the cabin with its seats, the engine bay and the boot.
void addInterior(
    const VehicleRecipe& recipe,
    const VehicleFrame& frame,
    const Hull& hull,
    const ShapeDetail& detail,
    ShapeDraft& draft);

}  // namespace MakersDozen::Vehicles
