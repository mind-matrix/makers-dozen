#pragma once

#include <optional>
#include <vector>

#include "Junk/Physics/Shape.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"

namespace MakersDozen::Driving {

/// The shapes that make up a boat with the measures `frame`: its hulls, what stands on them, its mast and its motor.
[[nodiscard]] std::vector<std::optional<Junk::Physics::Shape>> hullSectionsOf(const Vehicles::VehicleFrame& frame);

}  // namespace MakersDozen::Driving
