#pragma once

#include "Hull.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "ShapeDraft.h"

namespace MakersDozen::Vehicles {

/// Where the people and the controls inside a vehicle are.
struct InteriorPlan {
    /// The hips of the driver and of the front passenger.
    Junk::Core::Vec3 m_driver{};
    Junk::Core::Vec3 m_passenger{};
    /// The middle of the back seat, when there is one.
    Junk::Core::Vec3 m_backSeat{};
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
