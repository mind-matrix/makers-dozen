#pragma once

#include <vector>

#include "Junk/Core/Aabb.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Water/FloatingHull.h"

namespace MakersDozen::Driving {

/// The columns that the hull or the floats with the measures `boat` are made of.
[[nodiscard]] std::vector<Water::HullColumn> columnsOf(const Vehicles::BoatMeasures& boat);

/// What has a box with the bounds `bounds` in the space of its body float with the share `deep` of its height under
/// water when it weighs `mass` kilograms.
[[nodiscard]] Water::FloatingHull boxAfloat(const Junk::Core::Aabb& bounds, float mass, float deep);

}  // namespace MakersDozen::Driving
